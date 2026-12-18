#include <algorithm>
#include <array>
#include <cstdlib>
#include <format>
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

// What a step routine tells the runner (distortion-world.md, Step triggers and sequences): run it again next frame;
// go on to the next routine in this frame, or in the next; or end the op, the next starting in this frame.
enum class Step : std::uint8_t { Stay, Next, Later, Done };

struct Context {
	const Zone &zone;
	FieldState &field;
	State &state;
	script::ScriptState &scripts;
	const Op &op;
	std::uint16_t &counter;  // frames the routine has counted
	const StartScript &start;
};

using Routine = Result<Step> (*)(Context &);

constexpr std::uint32_t kProgressBits = 32;
// Op 8 and condition kind 7 name event flags from here (distortion-world.md, the ops' table).
constexpr std::uint16_t kFirstSequenceFlag = 0x9AE;

// The frames a routine waits, `frames` in all: stays until its counter reaches them.
Step wait(Context &c, std::uint32_t frames) {
	return ++c.counter >= frames ? Step::Done : Step::Stay;
}

Result<void> setBit(FieldState &field, std::uint32_t bit, bool on) {
	if (bit >= kProgressBits) {
		return fail(std::format("distortion op: progress bit {}", bit));
	}
	field.distortion = on ? field.distortion | 1u << bit : field.distortion & ~(1u << bit);
	return {};
}

void listed(Context &c, std::uint16_t id, bool remove) {
	c.scripts.listedPeople.push_back({id, remove});
}

// Op 0: a movement action. Only the player's hops (0x75-0x78) are made.
constexpr std::uint32_t kHopActionUp = 0x75, kHopActionRight = 0x78;
constexpr std::array<Facing, 4> kHopActionFacing{Facing::Up, Facing::Down, Facing::Left, Facing::Right};

Result<Step> giveAction(Context &c) {
	if (c.op.value != kPlayerPerson || c.op.action < kHopActionUp || c.op.action > kHopActionRight) {
		return fail(std::format("distortion op 0: action {:#x} for person {:#x} is not built", c.op.action, c.op.value));
	}
	if (c.field.motion != Motion::Stand) {
		move(c.zone, c.field, c.state);
		return Step::Stay;
	}
	c.field.facing = kHopActionFacing[c.op.action - kHopActionUp];
	c.field.motion = Motion::Leap;
	c.field.frame = 0;
	c.field.length = kHopFrames;
	return Step::Later;
}

Result<Step> endAction(Context &c) {
	move(c.zone, c.field, c.state);
	return c.field.motion == Motion::Stand ? Step::Done : Step::Stay;
}

// Op 1: a platform's move, carrying the player or not: a frame to start, a 12-frame judder, then the travel.
constexpr std::uint16_t kJudderFrames = 12;
constexpr std::int64_t kUnitsPerTile = 16, kFxOne = 1 << 12;

std::uint32_t travelFrames(const Op &op) {
	const std::array<std::int16_t, 3> tiles{op.move.x, op.move.y, op.move.z};
	std::uint32_t most = 0;
	for (std::size_t k = 0; k < tiles.size(); ++k) {
		if (tiles[k] != 0 && op.speed[k] != 0) {
			const std::int64_t units = std::abs(std::int64_t{tiles[k]}) * kUnitsPerTile * kFxOne;
			const std::int64_t speed = std::abs(std::int64_t{op.speed[k]});
			most = std::max(most, static_cast<std::uint32_t>((units + speed - 1) / speed));
		}
	}
	return most;
}

Result<Step> startPlatform(Context &) { return Step::Later; }
Result<Step> judder(Context &c) {
	if (wait(c, kJudderFrames) == Step::Stay) {
		return Step::Stay;
	}
	c.counter = 0;
	return Step::Later;
}
Result<Step> travel(Context &c) {
	if (++c.counter < travelFrames(c.op)) {
		return Step::Stay;
	}
	if (c.op.carry) {
		const Tile from = tileOf(c.zone, c.field);
		const Tile to{static_cast<std::int16_t>(from.x + c.op.move.x), static_cast<std::int16_t>(from.y + c.op.move.y),
					  static_cast<std::int16_t>(from.z + c.op.move.z)};
		c.field.x += c.op.move.x;
		c.field.z += c.op.move.z;
		c.field.y += c.op.move.y * FieldWorld::kTileUnits;
		if (const auto r = regionAt(c.zone, to)) {
			c.state.region = *r;
			c.state.plane = planeOf(c.zone.data.regions[*r].face);
		}
	}
	return Step::Done;
}

// Op 2 and 3: a listed person put up, or taken away. Op 2 names the person's zone: the field holds the records of the
// zone and the next (field-movement.md, Listed people), and another zone fails.
Result<Step> putUp(Context &c) {
	if (c.op.zone != c.field.zone && c.op.zone != c.field.zone + 1) {
		return fail(std::format("distortion op 2: a person of zone {} in zone {}", c.op.zone, c.field.zone));
	}
	listed(c, static_cast<std::uint16_t>(c.op.value), false);
	return Step::Done;
}
Result<Step> takeAway(Context &c) {
	listed(c, static_cast<std::uint16_t>(c.op.value), true);
	return Step::Done;
}

// Op 5: the zone's script n, started in the frame; then the wait until it ends.
Result<Step> startScript(Context &c) {
	if (auto started = c.start(static_cast<std::uint16_t>(c.op.value)); !started) {
		return std::unexpected(started.error());
	}
	return Step::Later;
}
Result<Step> waitScript(Context &c) { return c.scripts.contexts.empty() ? Step::Done : Step::Stay; }

Result<Step> setProgress(Context &c) {
	if (auto set = script::setVariable(c.scripts, kProgressVariable, static_cast<std::uint16_t>(c.op.value)); !set) {
		return fail(set.error().message);
	}
	return Step::Done;
}

// Op 7: an effect object, drawing and sound only: a frame to start, then its life.
Result<Step> startEffect(Context &) { return Step::Later; }
Result<Step> effectLife(Context &c) { return wait(c, c.op.frames); }

Result<Step> setFlag(Context &c) {
	if (c.op.value >= kProgressBits) {
		return fail(std::format("distortion op 8: flag {}", c.op.value));
	}
	if (auto set = script::setFlag(c.scripts, static_cast<std::uint16_t>(kFirstSequenceFlag + c.op.value), true);
		!set) {
		return fail(set.error().message);
	}
	return Step::Done;
}

Result<Step> setBitOp(Context &c) {
	if (auto set = setBit(c.field, c.op.value, true); !set) {
		return std::unexpected(set.error());
	}
	return Step::Done;
}
Result<Step> clearBitOp(Context &c) {
	if (auto set = setBit(c.field, c.op.value, false); !set) {
		return std::unexpected(set.error());
	}
	return Step::Done;
}

// Op 11: Giratina (582's listed person 0x80) put up, then its descent, fade and wait: 177 + 90 + 30 frames.
constexpr std::uint16_t kGiratina = 0x80;
constexpr std::uint32_t kGiratinaFrames = 177 + 90 + 30;
Result<Step> giratinaUp(Context &c) {
	listed(c, kGiratina, false);
	return Step::Later;
}
Result<Step> giratinaWait(Context &c) { return wait(c, kGiratinaFrames); }

// Ops 12-14: zone 579's three boulders. Each puts up a person of 579, plays for a time, takes it away, sets two
// progress bits and puts up a person of 580; op 14 leaves the player facing left.
struct Boulder {
	std::uint16_t shown;
	std::array<std::uint8_t, 2> bits;
	std::uint16_t next;
};
constexpr std::uint8_t kFirstBoulderOp = 12;
constexpr std::array<Boulder, 3> kBoulders{{{0x83, {10, 13}, 0x84}, {0x84, {11, 14}, 0x85}, {0x85, {12, 15}, 0x83}}};
// Op 12's frames (the explainer's count); ops 13's and 14's are taken as the same, a guess.
constexpr std::uint32_t kBoulderFrames = 118;
constexpr std::uint8_t kSpinOp = 14;

const Boulder &boulderOf(const Op &op) { return kBoulders.at(op.number - kFirstBoulderOp); }

Result<Step> boulderUp(Context &c) {
	listed(c, boulderOf(c.op).shown, false);
	return Step::Later;
}
Result<Step> boulderEnd(Context &c) {
	if (wait(c, kBoulderFrames) == Step::Stay) {
		return Step::Stay;
	}
	const Boulder &b = boulderOf(c.op);
	listed(c, b.shown, true);
	for (const std::uint8_t bit : b.bits) {
		if (auto set = setBit(c.field, bit, true); !set) {
			return std::unexpected(set.error());
		}
	}
	listed(c, b.next, false);
	if (c.op.number == kSpinOp) {
		c.field.facing = Facing::Left;
	}
	return Step::Done;
}

// Ops 15 and 16: zone 582's light, in steps: 1 + 36 + 3 x 48 frames, and 16 + 3 x 48 + 8 (about; a guess).
constexpr std::uint32_t kLightOnFrames = 1 + 36 + 3 * 48, kLightOffFrames = 16 + 3 * 48 + 8;
Result<Step> lightOn(Context &c) { return wait(c, kLightOnFrames); }
Result<Step> lightOff(Context &c) { return wait(c, kLightOffFrames); }

// Each op's step routines, by op number; an empty list for an op not built (ops 4 and 10, the press sequences).
const std::array<std::vector<Routine>, kOpCount> &routines() {
	static const std::array<std::vector<Routine>, kOpCount> table = [] {
		std::array<std::vector<Routine>, kOpCount> t{};
		t[0] = {giveAction, endAction};
		t[1] = {startPlatform, judder, travel};
		t[2] = {putUp};
		t[3] = {takeAway};
		t[5] = {startScript, waitScript};
		t[6] = {setProgress};
		t[7] = {startEffect, effectLife};
		t[8] = {setFlag};
		t[9] = {setBitOp};
		t[11] = {giratinaUp, giratinaWait};
		t[12] = t[13] = t[14] = {boulderUp, boulderEnd};
		t[15] = {lightOn};
		t[16] = {lightOff};
		t[17] = {clearBitOp};
		return t;
	}();
	return table;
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

// Whether a trigger row's or a lift's condition holds (distortion-world.md, Step triggers and sequences): as a listed
// person's, with kind 6 never and kind 7 an event flag from kFirstSequenceFlag clear.
Result<bool> holds(ListedWhen when, std::uint16_t value, const FieldState &field, const script::ScriptState &scripts) {
	switch (when) {
	case ListedWhen::Added:
		return false;
	case ListedWhen::FlagClear: {
		auto on = script::flag(scripts, static_cast<std::uint16_t>(kFirstSequenceFlag + value));
		if (!on) {
			return fail(on.error().message);
		}
		return !*on;
	}
	default:
		return listedUp(ListedRecord{when, value, {}}, scripts, false, field.distortion);
	}
}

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
		auto up = holds(t.when, t.value, field, scripts);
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
	if (state.ride) {
		if (auto rode = rideFrame(tables, field, state); !rode) {
			return std::unexpected(rode.error());
		}
		return asked;
	}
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
		Context c{zone, field, state, scripts, op, r.counter, start};
		auto step = list.at(r.routine)(c);
		if (!step) {
			return std::unexpected(step.error());
		}
		if (*step == Step::Stay) {
			return asked;
		}
		r.counter = 0;
		const bool last = r.routine + 1u >= list.size();
		if (*step == Step::Done || last) {
			r.routine = 0;
			++r.op;
			continue;
		}
		++r.routine;
		if (*step == Step::Later) {
			return asked;
		}
	}
	state.sequence.reset();
	return asked;
}

}  // namespace pt::sim::distortion
