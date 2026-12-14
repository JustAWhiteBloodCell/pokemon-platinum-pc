#include <algorithm>
#include <array>
#include <format>
#include <functional>
#include <span>
#include <string>
#include <utility>

#include "sim/distortion.h"

// Step triggers, transitions being played, and the sequence runner (docs/design/distortion-world.md, Sequences).
namespace pt::sim::distortion {
namespace {

std::unexpected<rom::Error> fail(std::string message) {
	return std::unexpected(rom::Error{std::move(message)});
}

// What a step routine tells the runner: run it again next frame, go on to the next routine in this frame, or end the op.
enum class Step : std::uint8_t { Stay, Next, Done };

struct Context {
	FieldState &field;
	State &state;
	script::ScriptState &scripts;
	Running &running;
	std::uint32_t value;  // the op's argument word
	const StartScript &start;
};

using Routine = std::function<Result<Step>(Context &)>;

constexpr std::uint8_t kFlagBits = 32;

Result<Step> setProgress(Context &c) {
	if (auto set = script::setVariable(c.scripts, kProgressVariable, static_cast<std::uint16_t>(c.value)); !set) {
		return fail(set.error().message);
	}
	return Step::Done;
}

Result<Step> startScript(Context &c) {
	if (auto started = c.start(static_cast<std::uint16_t>(c.value)); !started) {
		return std::unexpected(started.error());
	}
	return Step::Next;
}

Result<Step> waitScript(Context &c) {
	return c.scripts.contexts.empty() ? Step::Done : Step::Stay;
}

Result<Step> setBit(Context &c) {
	if (c.value >= kFlagBits) {
		return fail(std::format("distortion op: progress bit {}", c.value));
	}
	c.field.distortion |= 1u << c.value;
	return Step::Done;
}

Result<Step> clearBit(Context &c) {
	if (c.value >= kFlagBits) {
		return fail(std::format("distortion op: progress bit {}", c.value));
	}
	c.field.distortion &= ~(1u << c.value);
	return Step::Done;
}

Result<Step> setFlag(Context &c) {
	if (c.value >= kFlagBits) {
		return fail(std::format("distortion op: flag {}", c.value));
	}
	c.state.flags |= 1u << c.value;
	return Step::Done;
}

// Each op's step routines, by op number; an empty list for an op not built yet (distortion-world.md, Step triggers
// and sequences, the ops' table).
const std::array<std::vector<Routine>, kOpCount> &routines() {
	static const std::array<std::vector<Routine>, kOpCount> table = [] {
		std::array<std::vector<Routine>, kOpCount> t{};
		t[5] = {startScript, waitScript};
		t[6] = {setProgress};
		t[8] = {setFlag};
		t[9] = {setBit};
		t[17] = {clearBit};  // its second routine is not read (distortion-world.md)
		return t;
	}();
	return table;
}

// Whether a trigger row's condition holds (distortion-world.md, Step triggers and sequences): as a listed person's,
// with kind 6 never and kind 7 the overlay's own flag clear.
Result<bool> holds(const Trigger &t, const FieldState &field, const State &state, const script::ScriptState &scripts) {
	switch (t.when) {
	case ListedWhen::Added:
		return false;
	case ListedWhen::FlagClear:
		return t.value < kFlagBits && (state.flags >> t.value & 1) == 0;
	default:
		return listedUp(ListedRecord{t.when, t.value, {}}, scripts, false, field.distortion);
	}
}

// A frame of the transition being played: the move is made at its last frame.
Asked turnFrame(const Zone &zone, FieldState &field, State &state) {
	Asked asked;
	const formats::tornworld::Transition &t = zone.data.transitions.at(state.turn->transition);
	if (++state.turn->frame < t.frames) {
		return asked;
	}
	field.x += t.move.x;
	field.z += t.move.z;
	field.y += t.move.y * FieldWorld::kTileUnits;
	field.facing = static_cast<Facing>(t.facing);
	if (t.face == formats::tornworld::kNoFace || t.region < 0) {
		state.plane = Plane::Normal;
		state.region.reset();
	} else {
		state.plane = planeOf(static_cast<formats::tornworld::Face>(t.face));
		state.region = static_cast<std::uint8_t>(t.region);
	}
	state.turn.reset();
	asked.sound = kTurnSound;
	return asked;
}

// A fixed spot: the zone, the facing, the tiles in the shared space, the least 0x4055 and the script.
struct Spot {
	std::uint16_t zone;
	Facing facing;
	std::array<Tile, 2> tiles;
	std::uint16_t atLeast;
	std::uint16_t script;
};

// Zone 581's way to Giratina's room and zone 582's way back (distortion-world.md, Fixed spots).
constexpr std::uint16_t kGiratinaWay = 581, kGiratinaRoom = 582, kAfterCyrus = 10;
constexpr std::array<Spot, 2> kSpots{{
	{kGiratinaWay, Facing::Up, {{{0x59, 0x41, 0x38}, {0x59, 0x41, 0x39}}}, kAfterCyrus, 2},
	{kGiratinaRoom, Facing::Down, {{{0xF, 1, 0x19}, {0xF, 1, 0x1A}}}, 0, 4},
}};

}  // namespace

std::optional<Facing> wayOf(const FieldInput &input) {
	if (input.dz != 0) {
		return input.dz < 0 ? Facing::Up : Facing::Down;
	}
	if (input.dx != 0) {
		return input.dx < 0 ? Facing::Left : Facing::Right;
	}
	return std::nullopt;
}

Result<std::optional<std::uint16_t>> spotScript(std::uint16_t number, const Zone &zone, const FieldState &field,
												const script::ScriptState &scripts) {
	const Tile at = tileOf(zone, field);
	for (const Spot &s : kSpots) {
		if (s.zone != number || s.facing != field.facing || !std::ranges::contains(s.tiles, at)) {
			continue;
		}
		auto progress = script::variable(scripts, kProgressVariable);
		if (!progress) {
			return fail(progress.error().message);
		}
		if (*progress >= s.atLeast) {
			return s.script;
		}
	}
	return std::nullopt;
}

Result<void> afterStep(const Zone &zone, const FieldState &field, State &state, const script::ScriptState &scripts) {
	if (busy(state)) {
		return {};
	}
	const Tile at = tileOf(zone, field);
	for (const Trigger &t : zone.triggers) {
		if (t.at != at) {
			continue;
		}
		auto up = holds(t, field, state, scripts);
		if (!up) {
			return std::unexpected(up.error());
		}
		if (*up) {
			state.sequence = Running{t.sequence};
			return {};
		}
	}
	return {};
}

Result<Asked> frame(const Tables &tables, const Zone &zone, FieldState &field, State &state,
					script::ScriptState &scripts, const StartScript &start) {
	if (state.turn) {
		return turnFrame(zone, field, state);
	}
	Asked asked;
	if (!state.sequence) {
		return asked;
	}
	Running &r = *state.sequence;
	if (r.sequence >= tables.sequences.size()) {
		return fail(std::format("distortion: no sequence {}", r.sequence));
	}
	const std::vector<Op> &ops = tables.sequences[r.sequence];
	while (r.op < ops.size() && ops[r.op].number != kOpEnd) {
		const Op &op = ops[r.op];
		if (op.number >= kOpCount || routines()[op.number].empty()) {
			return fail(std::format("distortion op {} is not built", op.number));
		}
		const std::vector<Routine> &list = routines()[op.number];
		Context c{field, state, scripts, r, op.value, start};
		auto step = list.at(r.routine)(c);
		if (!step) {
			return std::unexpected(step.error());
		}
		if (*step == Step::Stay) {
			return asked;
		}
		r.counter = 0;
		if (*step == Step::Next && r.routine + 1u < list.size()) {
			++r.routine;
			continue;
		}
		r.routine = 0;
		++r.op;
	}
	state.sequence.reset();
	return asked;
}

}  // namespace pt::sim::distortion
