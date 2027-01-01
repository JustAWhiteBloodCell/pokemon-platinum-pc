#include <algorithm>
#include <array>
#include <cstdlib>
#include <format>
#include <iterator>
#include <span>
#include <string>
#include <utility>

#include "script/movement.h"
#include "sim/distortion.h"

// Step triggers, transitions being played, and the sequence runner (docs/design/distortion-world.md, Sequences).
namespace pt::sim::distortion {
namespace {

std::unexpected<rom::Error> fail(std::string message) {
	return std::unexpected(rom::Error{std::move(message)});
}

// What a step routine tells the runner (distortion-world.md, Step triggers and sequences): run it again at the next
// step; go on to the next routine at once, or at the next step; or end the op, the next op starting at once.
enum class Step : std::uint8_t { Stay, Next, Later, Done };

struct Context {
	const Tables &tables;
	const Zone &zone;
	FieldState &field;
	State &state;
	script::ScriptState &scripts;
	const Op &op;
	std::uint16_t &counter;  // steps the routine has counted
	const StartScript &start;
};

using Routine = Result<Step> (*)(Context &);

constexpr std::uint32_t kProgressBits = 32;
// Op 8 and condition kind 7 name event flags from here (distortion-world.md, the ops' table).
constexpr std::uint16_t kFirstSequenceFlag = 0x9AE;

// The steps a routine waits, `steps` in all: stays until its counter reaches them.
Step wait(Context &c, std::uint32_t steps) {
	return ++c.counter >= steps ? Step::Done : Step::Stay;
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
		return Step::Stay;
	}
	c.field.facing = kHopActionFacing[c.op.action - kHopActionUp];
	c.field.motion = Motion::Leap;
	c.field.frame = 0;
	c.field.length = kHopFrames;
	return Step::Later;
}

Result<Step> endAction(Context &c) {
	return c.field.motion == Motion::Stand ? Step::Done : Step::Stay;
}

// Op 1: a platform's move, carrying the player or not: a step to start, a 12-step judder, then the travel.
constexpr std::uint16_t kJudderSteps = 12;
constexpr std::int64_t kUnitsPerTile = 16, kFxOne = 1 << 12;

std::uint32_t travelSteps(const Op &op) {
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
	if (wait(c, kJudderSteps) == Step::Stay) {
		return Step::Stay;
	}
	c.counter = 0;
	return Step::Later;
}
Result<Step> travel(Context &c) {
	if (++c.counter < travelSteps(c.op)) {
		if (c.op.carry) {
			c.field.drawShift = platformMoved(c.op, kPlatformTravel, c.counter);
		}
		return Step::Stay;
	}
	if (c.op.carry) {
		c.field.drawShift = {};
		const Tile from = tileOf(c.zone, c.field);
		const Tile to{static_cast<std::int16_t>(from.x + c.op.move.x), static_cast<std::int16_t>(from.y + c.op.move.y),
					  static_cast<std::int16_t>(from.z + c.op.move.z)};
		c.field.x += c.op.move.x;
		c.field.z += c.op.move.z;
		c.field.y += c.op.move.y * FieldWorld::kTileUnits;
		// The region is picked again: one open at the tile, else one whose box holds it (a platform over a gap); a tile
		// in no region's box is the normal map's (575's platforms down to height 1).
		c.state.region = regionAt(c.zone, to);
		for (std::size_t k = 0; !c.state.region && k < c.zone.data.regions.size(); ++k) {
			if (cell(c.zone, k, to)) {
				c.state.region = static_cast<std::uint8_t>(k);
			}
		}
		c.state.plane = c.state.region ? planeOf(c.zone.data.regions[*c.state.region].face) : Plane::Normal;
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

// Op 11: Giratina (582's listed person 0x80) put up, then its descent, fade and wait.
constexpr std::uint16_t kGiratina = 0x80;
constexpr std::uint32_t kGiratinaSteps = 176 + 91 + 30;
Result<Step> giratinaUp(Context &c) {
	listed(c, kGiratina, false);
	return Step::Later;
}
Result<Step> giratinaWait(Context &c) { return wait(c, kGiratinaSteps); }

// Ops 12-14: zone 579's three boulders. Each puts up a person of 579, plays for a time, takes it away, sets two
// progress bits and puts up a person of 580; op 14 leaves the player facing left.
struct Boulder {
	std::uint16_t shown;
	std::array<std::uint8_t, 2> bits;
	std::uint16_t next;
	std::uint32_t steps;
};
constexpr std::uint8_t kFirstBoulderOp = 12;
constexpr std::array<Boulder, 3> kBoulders{
	{{0x83, {10, 13}, 0x84, 378}, {0x84, {11, 14}, 0x85, 322}, {0x85, {12, 15}, 0x83, 371}}};
constexpr std::uint8_t kSpinOp = 14;

const Boulder &boulderOf(const Op &op) { return kBoulders.at(op.number - kFirstBoulderOp); }

Result<Step> boulderUp(Context &c) {
	listed(c, boulderOf(c.op).shown, false);
	return Step::Later;
}
Result<Step> boulderEnd(Context &c) {
	if (wait(c, boulderOf(c.op).steps) == Step::Stay) {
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

// Ops 15 and 16: zone 582's floors to Giratina, a group at a time: shown from the first to the last, hidden from the
// last (distortion-world.md, Floating floors).
constexpr std::uint32_t kFirstShown = 36, kFirstHidden = 16, kBetweenFloors = 48;
constexpr std::uint32_t kShowSteps = 132, kHideSteps = 168;
constexpr std::array<std::uint32_t, 3> kGroupsShown{1, 2, 3};
constexpr std::array<std::uint32_t, 3> kGroupsHidden{3, 2, 1};

Step changeFloors(Context &c, std::span<const std::uint32_t> groups, std::uint32_t first, std::uint32_t steps,
				  bool shown) {
	const Step step = wait(c, steps);
	const std::uint32_t since = c.counter - std::min<std::uint32_t>(c.counter, first);
	if (c.counter >= first && since % kBetweenFloors == 0 && since / kBetweenFloors < groups.size()) {
		showFloors(c.zone, c.state, c.scripts, groups[since / kBetweenFloors], shown);
	}
	return step;
}

Result<Step> showGroups(Context &c) { return changeFloors(c, kGroupsShown, kFirstShown, kShowSteps, true); }
Result<Step> hideGroups(Context &c) { return changeFloors(c, kGroupsHidden, kFirstHidden, kHideSteps, false); }

// Ops 10 and 4: the wall walks between 577 and 579, started by a press (distortion-world.md, Wall walks). The player
// is held while the move runs at the record's speed on its axis: a step to start; a tile at half speed; on at full
// speed until a tile is left, the zone changing on the step after the mid target; the last tile, then the tile move
// all at once and the plane (1 going down, 5 going up); then the player's actions.
constexpr std::int64_t kTileFx = kUnitsPerTile * kFxOne;
constexpr Plane kBelowPlane = Plane::Normal, kAbovePlane = Plane::Ceiling;
constexpr std::array<std::uint16_t, 2> kDownActions{0x0A, 0x06};
// Op 4's actions 0x97, 0x93 and 0x73 are slides: each moves the player a tile toward -x as it starts, facing right,
// then takes its steps; the plane stays.
constexpr std::array<std::uint16_t, 3> kUpSlideSteps{2, 4, 8};

std::uint16_t stepsFor(std::int64_t fx, const Op &op) {
	return static_cast<std::uint16_t>(fx / std::abs(std::int64_t{op.speed[op.axis]}));
}

Result<Step> wallStart(Context &c) {
	if (c.op.axis >= c.op.speed.size() || c.op.speed[c.op.axis] == 0) {
		return fail(std::format("distortion op {}: no speed on its axis", c.op.number));
	}
	return Step::Later;
}
// A wait that goes on to the next routine at the next step.
Step waitThen(Context &c, std::uint32_t steps) { return wait(c, steps) == Step::Stay ? Step::Stay : Step::Later; }
Result<Step> wallFirst(Context &c) { return waitThen(c, stepsFor(2 * kTileFx, c.op)); }
Result<Step> wallLong(Context &c) {
	// The mid target is reached this many steps in; the zone changes on the next.
	const std::uint16_t mid = stepsFor(std::abs(std::int64_t{c.op.mid}) - kTileFx, c.op);
	if (c.counter == mid) {
		const auto here = c.tables.zones.find(c.field.zone);
		if (here == c.tables.zones.end()) {
			return fail(std::format("distortion op {}: zone {} has no data", c.op.number, c.field.zone));
		}
		const auto there = c.op.down ? std::next(here) : here == c.tables.zones.begin() ? c.tables.zones.end()
																						 : std::prev(here);
		if (there == c.tables.zones.end()) {
			return fail(std::format("distortion op {}: no zone {} zone {}", c.op.number, c.op.down ? "below" : "above",
									c.field.zone));
		}
		c.field.zone = there->first;
		if (c.op.down) {  // op 10 puts up 579's lift up to 577 (kLoopBit; the moment is a guess)
			c.state.liftBits = static_cast<std::uint16_t>(c.state.liftBits | 1u << kLoopBit);
		}
		c.field.x += here->second.origin.x - there->second.origin.x;
		c.field.z += here->second.origin.z - there->second.origin.z;
		c.field.y += (here->second.origin.y - there->second.origin.y) * FieldWorld::kTileUnits;
	}
	return waitThen(c, stepsFor(std::abs(std::int64_t{c.op.target}) - 2 * kTileFx, c.op));
}
Result<Step> wallLast(Context &c) {
	if (wait(c, stepsFor(kTileFx, c.op)) == Step::Stay) {
		return Step::Stay;
	}
	c.field.x += c.op.move.x;
	c.field.z += c.op.move.z;
	c.field.y += c.op.move.y * FieldWorld::kTileUnits;
	const auto zone = c.tables.zones.find(c.field.zone);
	if (zone == c.tables.zones.end()) {
		return fail(std::format("distortion op {}: zone {} has no data", c.op.number, c.field.zone));
	}
	c.state.region = regionAt(zone->second, tileOf(zone->second, c.field));
	c.state.plane = c.op.down ? kBelowPlane : kAbovePlane;
	return Step::Later;
}
// Op 10's actions, on the normal map: given to the field as a movement list, as command 94 gives one; the op ends
// when the field has played it.
Result<Step> wallActions(Context &c) {
	const auto mine = [](const auto &m) { return m.object == script::kPlayerObject; };
	if (c.counter == 0) {
		script::MoveRequest request{script::kPlayerObject, {}};
		for (const std::uint16_t code : kDownActions) {
			if (!script::action(code)) {
				return fail(std::format("distortion op {}: action {:#x} is not built", c.op.number, code));
			}
			request.steps.push_back({code, 1});
		}
		c.scripts.moves.push_back(std::move(request));
		++c.scripts.moving;
		c.counter = 1;
		return Step::Stay;
	}
	const bool playing = std::ranges::any_of(c.scripts.moves, mine) || std::ranges::any_of(c.field.scripted, mine);
	return playing ? Step::Stay : Step::Done;
}

// Op 4's slides (kUpSlideSteps), played here: the field's movement lists have no slide. The frame or two the game may
// take between them is not made.
Result<Step> wallSlides(Context &c) {
	std::uint16_t start = 0;
	for (const std::uint16_t steps : kUpSlideSteps) {
		if (c.counter == start) {
			--c.field.x;
			c.field.facing = Facing::Right;
		}
		start = static_cast<std::uint16_t>(start + steps);
	}
	return ++c.counter >= start ? Step::Done : Step::Stay;
}

// Each op's step routines, by op number.
const std::array<std::vector<Routine>, kOpCount> &routines() {
	static const std::array<std::vector<Routine>, kOpCount> table = [] {
		std::array<std::vector<Routine>, kOpCount> t{};
		t[0] = {giveAction, endAction};
		t[1] = {startPlatform, judder, travel};
		t[2] = {putUp};
		t[3] = {takeAway};
		t[4] = {wallStart, wallFirst, wallLong, wallLast, wallSlides};
		t[10] = {wallStart, wallFirst, wallLong, wallLast, wallActions};
		t[5] = {startScript, waitScript};
		t[6] = {setProgress};
		t[7] = {startEffect, effectLife};
		t[8] = {setFlag};
		t[9] = {setBitOp};
		t[11] = {giratinaUp, giratinaWait};
		t[12] = t[13] = t[14] = {boulderUp, boulderEnd};
		t[15] = {showGroups};
		t[16] = {hideGroups};
		t[17] = {clearBitOp};
		return t;
	}();
	return table;
}

// A frame of the transition being played, kSequenceStep to each of the record's steps: the move is made at its last.
Asked turnFrame(const Zone &zone, FieldState &field, State &state) {
	Asked asked;
	const formats::tornworld::Transition &t = zone.data.transitions.at(state.turn->transition);
	if (++state.turn->frame < t.frames * kSequenceStep) {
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

bool wallPress(const Tables &tables, std::uint16_t number, const Zone &zone, const FieldState &field, State &state,
			   Facing way) {
	if (busy(state) || way != Facing::Right) {
		return false;
	}
	const Tile at = tileOf(zone, field);
	for (const Wall &w : tables.walls) {
		if (w.spot.zone == number && at.x == w.spot.at.x && at.y == w.spot.at.y && at.z >= w.spot.at.z &&
			at.z <= w.spot.lastZ) {
			state.sequence = Running{w.sequence};
			return true;
		}
	}
	return false;
}

bool carries(const Tables &tables, const State &state) {
	if (state.ride) {
		return true;
	}
	if (!state.sequence || state.sequence->sequence >= tables.sequences.size()) {
		return false;
	}
	const std::vector<Op> &ops = tables.sequences[state.sequence->sequence];
	const std::uint8_t n = state.sequence->op < ops.size() ? ops[state.sequence->op].number : kOpEnd;
	return n == 4 || n == 10;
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

std::array<std::int32_t, 3> platformMoved(const Op &op, std::uint8_t routine, std::uint16_t counter) {
	const std::array<std::int32_t, 3> whole{op.move.x * FieldWorld::kTileUnits, op.move.y * FieldWorld::kTileUnits,
											op.move.z * FieldWorld::kTileUnits};
	if (routine >= kPlatformDone) {
		return whole;
	}
	std::array<std::int32_t, 3> moved{};
	for (std::size_t axis = 0; routine == kPlatformTravel && axis < moved.size(); ++axis) {
		const std::int64_t along = std::int64_t{op.speed[axis]} * counter;
		moved[axis] = static_cast<std::int32_t>(
			std::clamp<std::int64_t>(along, std::min(whole[axis], 0), std::max(whole[axis], 0)));
	}
	return moved;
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
	// The player's hop goes on in every frame, the sequence's steps in every kSequenceStep-th. A movement list of the
	// player's is the field's to play: moved here too, each of its walks would take two tiles.
	if (!std::ranges::contains(field.scripted, script::kPlayerObject, &Scripted::object)) {
		move(zone, field, state);
	}
	Running &r = *state.sequence;
	if (r.rest != 0) {
		--r.rest;
		return asked;
	}
	r.rest = kSequenceStep - 1;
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
		Context c{tables, zone, field, state, scripts, op, r.counter, start};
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
