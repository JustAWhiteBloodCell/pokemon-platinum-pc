// The Distortion World's field (docs/design/distortion-world.md) on synthetic zones and tables built here; and, when
// PT_ROM names the player's ROM, its tables read whole.

#include <array>
#include <cstdlib>

#include "rom/rom.h"
#include "rom_fixture.h"
#include "script/state.h"
#include "sim/distortion.h"

using namespace pt;
using namespace pt::sim;
using namespace pt::sim::distortion;
using formats::tornworld::Face;
using formats::tornworld::Grid;
using test::Blob;

namespace {

constexpr std::uint16_t kBlock = 0x8000;
constexpr std::int16_t kHeight = 10;

formats::tornworld::Region region(Face face, Tile from, Tile size) {
	return {face, 0, from, size, 32, 32};
}

// Two floor regions side by side at height 10, x 0-15 and 16-31, and a wall (face 1) at x 32 rising from it. The
// first floor blocks (3, 5); the second leaves its x 16 open. A transition at (15, 10, 4) pressed right climbs the wall.
Zone zone() {
	Zone z;
	z.data.regions = {region(Face::Floor, {0, kHeight, 0}, {15, 0, 31}), region(Face::Floor, {16, kHeight, 0}, {15, 0, 31}),
					  region(Face::WallA, {32, kHeight, 0}, {0, 31, 31})};
	Grid first{}, second{}, wall{};
	first.fill(0);
	first[3 + 32 * 5] = kBlock;
	second.fill(0);
	wall.fill(0);
	z.grids = {first, second, wall};
	formats::tornworld::Transition up{};
	up.key = static_cast<std::int16_t>(Facing::Right);
	up.at = {31, kHeight, 4};
	up.move = {1, 1, 0};
	up.turn = -90;
	up.frames = 16;
	up.facing = static_cast<std::int16_t>(Facing::Up);
	up.face = 1;
	up.region = 2;
	z.data.transitions = {up};
	return z;
}

FieldState at(Tile t) {
	FieldState f;
	f.x = t.x;
	f.y = t.y * FieldWorld::kTileUnits;
	f.z = t.z;
	return f;
}

void planes() {
	PT_CHECK(next(Plane::Floor, {5, 1, 5}, Facing::Up) == (Tile{5, 1, 4}));
	PT_CHECK(next(Plane::Normal, {5, 1, 5}, Facing::Right) == (Tile{6, 1, 5}));
	PT_CHECK(next(Plane::WallA, {5, 1, 5}, Facing::Up) == (Tile{5, 2, 5}));
	PT_CHECK(next(Plane::WallA, {5, 1, 5}, Facing::Left) == (Tile{5, 1, 6}));
	PT_CHECK(next(Plane::WallB, {5, 1, 5}, Facing::Left) == (Tile{5, 1, 4}));
	PT_CHECK(next(Plane::Ceiling, {5, 1, 5}, Facing::Up) == (Tile{5, 1, 6}));
	PT_CHECK(planeOf(Face::Floor) == Plane::Floor && planeOf(Face::Ceiling) == Plane::Ceiling);
}

void cells() {
	const Zone z = zone();
	PT_CHECK(cell(z, 0, {3, kHeight, 5}) == kBlock);
	PT_CHECK(cell(z, 0, {4, kHeight, 5}) == 0);
	PT_CHECK(!cell(z, 0, {16, kHeight, 5}));      // past the box
	PT_CHECK(!cell(z, 0, {4, kHeight + 1, 5}));   // above it
	PT_CHECK(!cell(z, 3, {4, kHeight, 5}));       // no such region
	// On a wall of face 1, u counts down from the top: the cell of height 10 + 31 is column 0.
	Zone w = z;
	w.grids[2][0 + 32 * 7] = kBlock;
	PT_CHECK(cell(w, 2, {32, kHeight + 31, 7}) == kBlock && cell(w, 2, {32, kHeight, 7}) == 0);
	State s;
	s.plane = Plane::Floor;
	s.region = 0;
	PT_CHECK(regionFor(z, s, {4, kHeight, 5}) == 0);
	PT_CHECK(!regionFor(z, s, {3, kHeight, 5}));
	PT_CHECK(regionFor(z, s, {16, kHeight, 5}) == 1);  // across into the next floor
	PT_CHECK(!regionFor(z, s, {32, kHeight, 5}));      // a wall is another face
	s.region.reset();
	PT_CHECK(!regionFor(z, s, {4, kHeight, 5}));
}

// Frames of the walk with `input` held until the player stands again after a motion; returns the frames taken.
int walkUntilStill(const Zone &z, FieldState &f, State &s, const FieldInput &input) {
	int frames = 0;
	do {
		walk(z, f, s, input, false);
		++frames;
	} while ((f.motion == Motion::Stand || frames < 2) && frames < 100);
	while (f.motion != Motion::Stand && frames < 200) {
		walk(z, f, s, input, false);
		++frames;
	}
	return frames;
}

void walking() {
	Zone z = zone();
	z.grids[0][6 + 32 * 4] = kHopRight;
	FieldState f = at({4, kHeight, 4});
	f.facing = Facing::Down;
	State s;
	s.plane = Plane::Floor;
	s.region = 0;
	const FieldInput right{1, 0, false, false};
	walkUntilStill(z, f, s, right);  // a turn
	PT_CHECK(f.facing == Facing::Right && tileOf(z, f) == (Tile{4, kHeight, 4}));
	walkUntilStill(z, f, s, right);
	PT_CHECK(tileOf(z, f) == (Tile{5, kHeight, 4}));
	walkUntilStill(z, f, s, right);  // the hop tile ahead: 3 tiles on
	PT_CHECK(tileOf(z, f) == (Tile{8, kHeight, 4}));
	// Into the next floor region at x 16.
	f = at({15, kHeight, 4});
	f.facing = Facing::Right;
	walkUntilStill(z, f, s, right);
	PT_CHECK(tileOf(z, f) == (Tile{16, kHeight, 4}) && s.region == 1);
	// The blocked cell (3, 5): a bump, and no move.
	f = at({4, kHeight, 5});
	f.facing = Facing::Left;
	s.region = 0;
	const int frames = walkUntilStill(z, f, s, FieldInput{-1, 0, false, false});
	PT_CHECK(tileOf(z, f) == (Tile{4, kHeight, 5}) && frames >= kBumpFrames);
	// Up a wall: y grows.
	f = at({32, kHeight, 4});
	f.facing = Facing::Up;
	s.plane = Plane::WallA;
	s.region = 2;
	walkUntilStill(z, f, s, FieldInput{0, -1, false, false});
	PT_CHECK(tileOf(z, f) == (Tile{32, kHeight + 1, 4}) && f.z == 4);
	// The field state keeps the zone grid's tile: the shared space's is moved by the zone's origin.
	Zone moved = zone();
	moved.origin = {100, 200, 300};
	f = at({4, 1, 4});
	PT_CHECK(tileOf(moved, f) == (Tile{104, 201, 304}));
}

void transitions() {
	const Zone z = zone();
	const Tables tables;
	FieldState f = at({31, kHeight, 4});
	State s;
	s.plane = Plane::Floor;
	s.region = 1;
	PT_CHECK(!press(z, f, s, Facing::Up) && !s.turn);
	PT_CHECK(press(z, f, s, Facing::Right) && s.turn && busy(s));
	script::ScriptState scripts;
	const StartScript none = [](std::uint16_t) -> Result<void> { return {}; };
	for (int k = 0; k < 16 * kSequenceStep - 1; ++k) {
		auto a = frame(tables, z, f, s, scripts, none);
		PT_CHECK(a && !a->sound && s.turn);
	}
	auto last = frame(tables, z, f, s, scripts, none);
	PT_CHECK(last && last->sound == kTurnSound && !s.turn);
	PT_CHECK(f.x == 32 && f.z == 4 && tileOf(z, f).y == kHeight + 1 && f.facing == Facing::Up);
	PT_CHECK(s.plane == Plane::WallA && s.region == 2);
}

Op op(std::uint8_t number, std::uint32_t value = 0) {
	Op o;
	o.number = number;
	o.value = value;
	return o;
}

const Op kEnd = op(kOpEnd);

// A trigger on (4, 10, 4) while 0x4055 = 1, whose sequence starts zone script 4, waits for it, then sets 0x4055 to
// 2; and one on (5, 10, 4) whose sequence has op 4, not built.
void sequences() {
	Zone z = zone();
	Tables tables;
	tables.sequences = {{op(5, 4), op(6, 2), kEnd}, {op(4), kEnd}};
	z.triggers = {{{4, kHeight, 4}, ListedWhen::ProgressIs, 1, 0}, {{5, kHeight, 4}, ListedWhen::Always, 0, 1}};
	script::ScriptState scripts;
	FieldState f = at({4, kHeight, 4});
	State s;
	PT_CHECK(afterStep(z, f, s, scripts) && !s.sequence);  // 0x4055 is 0
	PT_CHECK(script::setVariable(scripts, kProgressVariable, 1));
	PT_CHECK(afterStep(z, f, s, scripts) && s.sequence);
	std::vector<std::uint16_t> started;
	const StartScript start = [&](std::uint16_t n) -> Result<void> {
		started.push_back(n);
		scripts.contexts.emplace_back();
		return {};
	};
	PT_CHECK(frame(tables, z, f, s, scripts, start) && started == std::vector<std::uint16_t>{4} && s.sequence);
	PT_CHECK(frame(tables, z, f, s, scripts, start) && started.size() == 1 && s.sequence);  // the script runs
	scripts.contexts.clear();
	PT_CHECK(frame(tables, z, f, s, scripts, start) && !s.sequence);
	PT_CHECK(script::variable(scripts, kProgressVariable) == 2);
	State t;
	PT_CHECK(afterStep(z, at({5, kHeight, 4}), t, scripts) && t.sequence);
	PT_CHECK(!frame(tables, z, f, t, scripts, start));
}

// Condition kinds 6 (never) and 7 (event flag 0x9AE + v clear), and ops 8, 9 and 17.
void conditions() {
	Zone z = zone();
	Tables tables;
	tables.sequences = {{op(8, 1), op(9, 16), kEnd}, {op(17, 16), kEnd}};
	z.triggers = {{{4, kHeight, 4}, ListedWhen::Added, 0, 0}, {{4, kHeight, 4}, ListedWhen::FlagClear, 1, 0},
				  {{4, kHeight, 4}, ListedWhen::BitSet, 16, 1}};
	script::ScriptState scripts;
	FieldState f = at({4, kHeight, 4});
	State s;
	const StartScript none = [](std::uint16_t) -> Result<void> { return {}; };
	PT_CHECK(afterStep(z, f, s, scripts) && s.sequence && s.sequence->sequence == 0);
	PT_CHECK(frame(tables, z, f, s, scripts, none) && !s.sequence && (f.distortion >> 16 & 1));
	PT_CHECK(script::flag(scripts, 0x9AF) == true);
	PT_CHECK(afterStep(z, f, s, scripts) && s.sequence && s.sequence->sequence == 1);
	PT_CHECK(frame(tables, z, f, s, scripts, none) && !s.sequence && !(f.distortion >> 16 & 1));
}

// Frames until the sequence ends, at most `most`.
// The frame, from a sequence's first, in which it takes its `steps`-th step.
constexpr int frameOf(int steps) { return kSequenceStep * (steps - 1) + 1; }

int framesOf(const Tables &tables, const Zone &z, FieldState &f, State &s, script::ScriptState &scripts, int most) {
	const StartScript none = [](std::uint16_t) -> Result<void> { return {}; };
	for (int n = 1; n <= most; ++n) {
		if (!frame(tables, z, f, s, scripts, none)) {
			return -1;
		}
		if (!s.sequence) {
			return n;
		}
	}
	return most + 1;
}

// Zone 575's platform pair (distortion-ops.txt): op 1 carries the player 8 tiles on z at 4 units a step (1 + 12 + 32
// steps), op 0 hops the player 3 tiles up, and op 1 goes back empty.
void platforms() {
	Zone z = zone();
	Tables tables;
	Op ride = op(1);
	ride.object = 1;
	ride.carry = true;
	ride.move = {0, 0, -8};
	ride.speed = {0, 0, 4 << 12};
	Op back = ride;
	back.carry = false;
	back.move = {0, 0, 8};
	Op hop = op(0, kPlayerPerson);
	hop.action = 0x75;
	tables.sequences = {{ride, kEnd}, {hop, kEnd}, {back, kEnd}, {op(0, 3), kEnd}};
	script::ScriptState scripts;
	FieldState f = at({4, kHeight, 20});
	State s;
	s.plane = Plane::Floor;
	s.region = 0;
	s.sequence = Running{0};
	PT_CHECK(framesOf(tables, z, f, s, scripts, 100) == frameOf(1 + 12 + 32));
	PT_CHECK(f.x == 4 && f.z == 12 && s.region == 0);
	s.sequence = Running{1};
	const int hopped = framesOf(tables, z, f, s, scripts, 100);
	PT_CHECK(hopped > kHopFrames && hopped < kHopFrames + 6 && f.z == 9 && f.facing == Facing::Up);
	s.sequence = Running{2};
	PT_CHECK(framesOf(tables, z, f, s, scripts, 100) == frameOf(1 + 12 + 32) && f.z == 9);
	s.sequence = Running{3};
	PT_CHECK(framesOf(tables, z, f, s, scripts, 100) == -1);  // a person's action is not built
}

// The region a carry picks (575's platforms, found by distortion_walk_test): onto a blocked cell of a floor, that
// floor's region; down out of every region's box, the normal map with no region; and a hop there keeps none.
void platformRegions() {
	Zone z = zone();
	Tables tables;
	Op across = op(1);
	across.object = 1;
	across.carry = true;
	across.move = {0, 0, -1};
	across.speed = {0, 0, 16 << 12};
	Op down = across;
	down.move = {0, -8, 0};
	down.speed = {0, 16 << 12, 0};
	Op hop = op(0, kPlayerPerson);
	hop.action = 0x75;
	tables.sequences = {{across, kEnd}, {down, kEnd}, {hop, kEnd}};
	script::ScriptState scripts;
	FieldState f = at({3, kHeight, 6});
	State s;
	s.plane = Plane::Floor;
	s.region = 1;
	s.sequence = Running{0};
	PT_CHECK(framesOf(tables, z, f, s, scripts, 100) > 0 && f.z == 5 && s.region == 0 && s.plane == Plane::Floor);
	s.sequence = Running{1};
	PT_CHECK(framesOf(tables, z, f, s, scripts, 100) > 0 && f.y == (kHeight - 8) * FieldWorld::kTileUnits);
	PT_CHECK(!s.region && s.plane == Plane::Normal);
	s.sequence = Running{2};
	PT_CHECK(framesOf(tables, z, f, s, scripts, 100) > 0 && f.z == 2 && !s.region && s.plane == Plane::Normal);
}

// Ops 2 and 3 ask for listed people (op 2's of this zone or the next); 7 waits out its effect; 12 plays a boulder
// and sets its bits; 11 is Giratina.
void people() {
	Zone z = zone();
	Tables tables;
	Op shown = op(2, 0x80);
	shown.zone = 575;
	Op effect = op(7);
	effect.frames = 48;
	tables.sequences = {{shown, op(3, 0x81), kEnd}, {effect, kEnd}, {op(12), kEnd}, {op(11), kEnd}};
	script::ScriptState scripts;
	FieldState f = at({4, kHeight, 4});
	f.zone = 574;
	State s;
	s.sequence = Running{0};
	PT_CHECK(framesOf(tables, z, f, s, scripts, 10) == 1);
	PT_CHECK((scripts.listedPeople == std::vector<script::ListedPerson>{{0x80, false}, {0x81, true}}));
	scripts.listedPeople.clear();
	// A person of a zone the field does not hold: neither this zone nor the next.
	FieldState far = f;
	far.zone = 573;
	State g;
	g.sequence = Running{0};
	PT_CHECK(!frame(tables, z, far, g, scripts, {}));
	s.sequence = Running{1};
	PT_CHECK(framesOf(tables, z, f, s, scripts, 100) == frameOf(1 + 48));
	s.sequence = Running{2};
	PT_CHECK(framesOf(tables, z, f, s, scripts, 800) == frameOf(1 + 378));
	PT_CHECK((f.distortion >> 10 & 1) && (f.distortion >> 13 & 1));
	PT_CHECK((scripts.listedPeople ==
			  std::vector<script::ListedPerson>{{0x83, false}, {0x83, true}, {0x84, false}}));
	scripts.listedPeople.clear();
	s.sequence = Running{3};
	PT_CHECK(framesOf(tables, z, f, s, scripts, 800) == frameOf(1 + 297));
	PT_CHECK((scripts.listedPeople == std::vector<script::ListedPerson>{{0x80, false}}));
}

// Zone 581's spot to Giratina's room takes 0x4055 of 10 or more and the player facing up.
void spots() {
	Zone z;
	z.origin = {74, 64, 32};
	FieldState f = at({0x59 - 74, 1, 0x38 - 32});
	f.facing = Facing::Up;
	script::ScriptState scripts;
	auto none = spotScript(581, z, f, scripts);
	PT_CHECK(none && !*none);
	PT_CHECK(script::setVariable(scripts, kProgressVariable, 10));
	auto two = spotScript(581, z, f, scripts);
	PT_CHECK(two && *two == 2);
	f.facing = Facing::Down;
	auto facing = spotScript(581, z, f, scripts);
	PT_CHECK(facing && !*facing);
	auto other = spotScript(580, z, f, scripts);
	PT_CHECK(other && !*other);
}

// An overlay loaded at kBase: the trigger table at kTriggerTable names zone 573's list, whose one row runs a sequence
// of op 5 (script 4) and op 6 (0x4055 = 2).
constexpr std::uint32_t kBase = 0x02249960;
Blob overlay() {
	Blob b(kTriggerTable + 0x100, 0);
	auto put = [&](std::size_t at, std::uint32_t w) {
		for (std::size_t k = 0; k < 4; ++k) {
			b[at + k] = static_cast<std::uint8_t>(w >> (8 * k));
		}
	};
	const std::size_t list = 0x10, sequence = 0x40, words = 0x60;
	put(kTriggerTable, 573);
	put(kTriggerTable + 4, kBase + list);
	put(list, 40 | (289u << 16));
	put(list + 4, 52);
	put(list + 8, 3 | (1u << 16));
	put(list + 12, kBase + sequence);
	put(sequence, 5);
	put(sequence + 4, kBase + words);
	put(sequence + 8, 6);
	put(sequence + 12, kBase + words + 4);
	put(sequence + 16, kOpEnd);
	put(words, 4);
	put(words + 4, 2);
	return b;
}

void parses() {
	const Blob b = overlay();
	auto t = parseTriggers(b, kBase);
	PT_CHECK(t && t->zones.size() == 1 && t->zones.at(573).size() == 1 && t->sequences.size() == 1);
	if (t) {
		const Trigger &r = t->zones.at(573)[0];
		PT_CHECK(r.at == (Tile{40, 289, 52}) && r.when == ListedWhen::ProgressIs && r.value == 1 && r.sequence == 0);
		const auto &ops = t->sequences[0];
		PT_CHECK(ops.size() == 3 && ops[0].number == 5 && ops[0].value == 4 && ops[1].value == 2);
	}
	Blob outside = b;
	outside[0x10 + 12 + 3] = 0x03;  // the sequence pointer past the code
	PT_CHECK(!parseTriggers(outside, kBase));
	Blob endless = b;
	endless[0x40 + 16] = 0;  // op 0 in place of the end: the ops after never end
	PT_CHECK(!parseTriggers(endless, kBase));
	Blob kind = b;
	kind[0x10 + 8] = 9;
	PT_CHECK(!parseTriggers(kind, kBase));
	Blob number = b;
	number[0x40] = 19;
	PT_CHECK(!parseTriggers(number, kBase));
	PT_CHECK(!parseTriggers(Blob(16, 0), kBase));
}

// The Distortion World's part is saved with the field state: a region, a transition and a sequence midway.
void saved() {
	FieldState f = at({31, kHeight, 4});
	f.distortionField.plane = Plane::Floor;
	f.distortionField.region = 1;
	f.distortionField.turn = Turn{0, 7};
	f.distortionField.sequence = Running{3, 1, 1, 9, 1};
	auto back = load(save(f));
	PT_CHECK(back && back->distortionField == f.distortionField);
	f.distortionField = {};
	back = load(save(f));
	PT_CHECK(back && back->distortionField == State{});
}

// Two zones, a lift between them: zone 1 (origin (10, 100, 20)) has a down lift at (15, 100, 25), linked to zone 2's
// up lift at (15, 68, 25) (origin (0, 60, 5)); row 0 moves 32 tiles down, 0.25 a step, setting lift bit 3 and clearing
// bit 4. Zone 1's lift 2 is placed by bit 9.
Tables lifted() {
	Tables t;
	t.zones[1].origin = {10, 100, 20};
	t.zones[2].origin = {0, 60, 5};
	t.lifts[1] = {Lift{0, {15, 100, 25}, 0, LiftKind::Down, 0, 2, kLiftAlways},
				  Lift{1, {16, 100, 25}, 0, LiftKind::Platform, 0, 3, kLiftAlways},
				  Lift{2, {17, 100, 25}, 0, LiftKind::Down, 1, 4, 9}};
	t.lifts[2] = {Lift{0, {15, 68, 25}, 0, LiftKind::Up, 0, 2, kLiftAlways}};
	t.rides = {RideRow{{0, -32, 0}, {0, -0x4000, 0}, kBitsWord, 3, 4}};
	return t;
}

// The step onto a lift starts its ride at the lift's height (not a platform's, nor one whose bit is clear); the move
// starts kRideStart frames on, a quarter tile every other frame; the zone is the other end's from the frame after the
// 65th step, the shared tile kept, and the row's bits change then; the ride ends on the other end's tile after the
// 128th.
void lifts() {
	const Tables t = lifted();
	script::ScriptState scripts;
	FieldState f;
	f.zone = 1;
	f.x = 5, f.z = 5, f.y = 3 * FieldWorld::kTileUnits;  // the map's ground; the lift puts the player at its height
	State s;
	s.liftBits = 1u << 4;
	PT_CHECK(rideLift(t, 1, t.zones.at(1), f, s, scripts) == true);
	PT_CHECK((s.ride == distortion::Ride{1, 0, 0, 0}) && f.y == 0);
	State none;
	FieldState platform = f, closed = f;
	platform.x = 6;
	closed.x = 7;
	PT_CHECK(rideLift(t, 1, t.zones.at(1), platform, none, scripts) == false && !none.ride);
	PT_CHECK(rideLift(t, 1, t.zones.at(1), closed, none, scripts) == false && !none.ride);
	State open;
	open.liftBits = 1u << 9;
	PT_CHECK(rideLift(t, 1, t.zones.at(1), closed, open, scripts) == true && open.ride);
	PT_CHECK(rideLift(t, 3, t.zones.at(1), f, none, scripts) == false);
	int first = -1, switched = -1, ended = -1;
	for (int frame = 1; frame <= 400 && ended < 0; ++frame) {
		const std::int32_t y = f.y;
		const std::uint16_t zone = f.zone;
		PT_CHECK(rideFrame(t, f, s).has_value());
		if (first < 0 && f.y != y) {
			first = frame;
		}
		if (switched < 0 && f.zone != zone) {
			switched = frame;
		}
		if (!s.ride) {
			ended = frame;
		}
	}
	PT_CHECK(first == kRideStart && switched == kRideStart + 2 * 64 + 1 && ended == kRideStart + 2 * 127);
	PT_CHECK(s.liftBits == 1u << 3);
	PT_CHECK(f.zone == 2 && tileOf(t.zones.at(2), f) == (Tile{15, 68, 25}));
}

// A lift whose row goes on with another (576's key 8: row 8, then row 9, through 577 to 579): zone 1's lift rides row
// 1, 32 down with word 2, then row 2, 32 more and the last; the zone changes once, past half of row 2, to zone 2 64
// tiles below, and the bit set is row 1's, the lift's own: the last row's is not used.
void chainedLift() {
	Tables t = lifted();
	t.zones[2].origin = {0, 36, 5};
	t.lifts[1][0].row = kLoopRow - 1;
	t.lifts[2][0].at = {15, 36, 25};
	t.rides.resize(kLoopRow + 1, t.rides[0]);
	t.rides[kLoopRow - 1] = RideRow{{0, -32, 0}, {0, -0x4000, 0}, kLoopRow, 6, kNoLiftBit};
	t.rides[kLoopRow] = RideRow{{0, -32, 0}, {0, -0x4000, 0}, kBitsWord, 5, kNoLiftBit};  // 576's row 9 names none
	script::ScriptState scripts;
	FieldState f;
	f.zone = 1;
	f.x = 5, f.z = 5;
	State s;
	s.liftBits = 0;
	PT_CHECK(rideLift(t, 1, t.zones.at(1), f, s, scripts) == true && s.ride && s.ride->row == kLoopRow - 1);
	int switches = 0, ended = -1;
	for (int frame = 1; frame <= 800 && ended < 0; ++frame) {
		const std::uint16_t zone = f.zone;
		PT_CHECK(rideFrame(t, f, s).has_value());
		switches += f.zone != zone;
		if (!s.ride) {
			ended = frame;
		}
	}
	PT_CHECK(ended > 0 && switches == 1 && s.liftBits == (1u << 6 | 1u << kLoopBit));
	PT_CHECK(f.zone == 2 && tileOf(t.zones.at(2), f) == (Tile{15, 36, 25}));
}

// A lift of key 13 (579's up to 577) sets bit 3 and clears bit 4 as its ride starts, over its row's own bits; the
// world starts at kFirstLiftBits.
void keyedLift() {
	Tables t = lifted();
	t.lifts[1][0].row = 13;
	t.rides.resize(14, t.rides[0]);
	script::ScriptState scripts;
	FieldState f;
	f.zone = 1;
	f.x = 5, f.z = 5;
	State s;
	PT_CHECK(s.liftBits == kFirstLiftBits);
	s.liftBits = 1u << 4 | 1u << 9;
	PT_CHECK(rideLift(t, 1, t.zones.at(1), f, s, scripts) == true && s.liftBits == (1u << 3 | 1u << 9));
}

// Zone 577's wall walk down to 579 (op 10; distortion-world.md, Wall walks): only holding right on the spot starts it;
// the zone is 579 from step 354, the tile moves 42 down at step 681 with plane 1, then the player's two walks left
// go to the field as a movement list, and the op ends when the field has played it.
void walls() {
	Tables t;
	t.zones[577].origin = {57, 160, 34};
	t.zones[579].origin = {57, 128, 34};
	Op down = op(10);
	down.axis = 1;
	down.down = true;
	down.move = {0, -42, 0};
	down.target = -664 << 12;
	down.mid = -21 << 16;
	down.speed = {0, -0x1000, 0};
	t.sequences = {{down, kEnd}};
	t.walls = {{kWallSpots[0], 0}};
	script::ScriptState scripts;
	FieldState f;
	f.zone = 577;
	f.x = 0x68 - 57, f.z = 0x4D - 34, f.y = (0xAA - 160) * FieldWorld::kTileUnits;
	State s;
	PT_CHECK(!wallPress(t, 579, t.zones.at(577), f, s, Facing::Right) && !s.sequence);
	PT_CHECK(!wallPress(t, 577, t.zones.at(577), f, s, Facing::Left) && !s.sequence);
	PT_CHECK(wallPress(t, 577, t.zones.at(577), f, s, Facing::Right) && s.sequence && carries(t, s));
	int zoned = -1, moved = -1, asked = -1;
	const std::int32_t y = f.y;
	for (int frame = 1; frame <= 1600 && asked < 0; ++frame) {
		const std::uint16_t zone = f.zone;
		PT_CHECK(distortion::frame(t, t.zones.at(f.zone), f, s, scripts, {}).has_value());
		if (zoned < 0 && f.zone != zone) {
			zoned = frame;
		}
		if (moved < 0 && f.zone == 579 && f.y != y + 32 * FieldWorld::kTileUnits) {
			moved = frame;
		}
		if (!scripts.moves.empty()) {
			asked = frame;
		}
	}
	PT_CHECK(zoned == frameOf(354) && moved == frameOf(681) && asked == frameOf(682) && s.sequence && scripts.moving == 1);
	PT_CHECK((scripts.moves == std::vector<script::MoveRequest>{{script::kPlayerObject, {{0x0A, 1}, {0x06, 1}}}}));
	PT_CHECK(f.zone == 579 && s.plane == Plane::Normal && tileOf(t.zones.at(579), f) == (Tile{0x68, 0x80, 0x4D}));
	const auto step = [&] {
		for (int n = 0; n < kSequenceStep && s.sequence; ++n) {
			PT_CHECK(distortion::frame(t, t.zones.at(f.zone), f, s, scripts, {}).has_value());
		}
	};
	step();
	PT_CHECK(s.sequence.has_value());  // not yet played
	// While the field plays the list, the walk it has under way is its own to end: the sequence moves no tile.
	f.scripted.push_back(Scripted{script::kPlayerObject, std::move(scripts.moves.front().steps), 0});
	scripts.moves.clear();
	f.motion = Motion::Walk;
	f.facing = Facing::Left;
	f.frame = 0;
	f.length = 1;
	step();
	PT_CHECK(s.sequence && f.motion == Motion::Walk && tileOf(t.zones.at(579), f) == (Tile{0x68, 0x80, 0x4D}));
	f.scripted.clear();
	f.motion = Motion::Stand;
	step();
	PT_CHECK(!s.sequence);
	// Op 4's walk up to 577's ceiling ends with three slides toward -x, facing right, at its steps 0, 2 and 6, the
	// plane staying 5.
	Op up = down;
	up.number = 4;
	up.down = false;
	up.move = {0, 42, 0};
	up.target = 664 << 12;
	up.mid = 20 << 16;
	up.speed = {0, 0x8000, 0};
	t.sequences = {{up, kEnd}};
	State u;
	u.sequence = Running{0};
	FieldState g = f;
	std::vector<std::int32_t> xs;
	bool failed = false;
	for (int frame = 1; frame <= 400 && !failed && u.sequence; ++frame) {
		failed = !distortion::frame(t, t.zones.at(g.zone), g, u, scripts, {}).has_value();
		if (u.plane == Plane::Ceiling) {
			xs.push_back(g.x);
		}
	}
	const std::int32_t landed = 0x68 - 57;
	PT_CHECK(!failed && !u.sequence && g.zone == 577 && u.plane == Plane::Ceiling && g.facing == Facing::Right);
	PT_CHECK(xs.size() >= 27 && g.x == landed - 3 && scripts.moves.empty());
	PT_CHECK(std::ranges::count(xs, landed - 1) == 4 && std::ranges::count(xs, landed - 2) == 8);
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("distortion_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	auto tables = readTables(*image);
	PT_CHECK(tables.has_value());
	if (!tables) {
		std::fprintf(stderr, "%s\n", tables.error().message.c_str());
		return;
	}
	PT_CHECK(tables->zones.size() == 10);
	const Zone &first = tables->zones.at(573);
	PT_CHECK(first.triggers.size() == 1 && first.triggers[0].at == (Tile{40, 289, 52}));
	const auto &ops = tables->sequences.at(first.triggers[0].sequence);
	PT_CHECK(ops.size() == 3 && ops[0].number == 5 && ops[0].value == 4 && ops[1].number == 6 && ops[1].value == 2);
	PT_CHECK(tables->zones.at(575).triggers.size() == 24 && tables->zones.at(575).grids.size() == 5);
	// Zone 575's platform rows: op 1 (a move on one axis), op 0 (the player's hop), op 1 (distortion-ops.txt, part 2).
	for (const Trigger &t : tables->zones.at(575).triggers) {
		const auto &platform = tables->sequences.at(t.sequence);
		PT_CHECK(platform.size() == 4 && platform[0].number == 1 && platform[1].number == 0 && platform[2].number == 1);
		PT_CHECK(platform[1].value == kPlayerPerson && platform[1].action >= 0x75 && platform[1].action <= 0x78);
		const int axes = (platform[0].move.x != 0) + (platform[0].move.y != 0) + (platform[0].move.z != 0);
		PT_CHECK(axes == 1);
	}
	// A trigger's tile is the zone grid's tile and ground height moved by the zone's origin: zone 574's.
	auto source = romFieldSource(*image);
	PT_CHECK(source.has_value());
	if (source) {
		FieldWorld world(std::move(*source));
		const Zone &last = tables->zones.at(574);
		const Tile t = last.triggers.at(0).at;
		auto y = world.height(574, t.x - last.origin.x, t.z - last.origin.z, 0);
		PT_CHECK(y && *y == (t.y - last.origin.y) * FieldWorld::kTileUnits);
		// 579's listed person 0x80 stands on its record's (75, 68) of the shared space, (18, 34) of 579's grid
		// (tools/harness/field_listed_people.py); the pit beside it, (76, 68) in the hole table, is (19, 34).
		auto people = world.people(579, script::ScriptState{});
		PT_CHECK(people.has_value());
		if (people) {
			const auto p = std::ranges::find(*people, std::uint16_t{0x80}, &Person::id);
			PT_CHECK(p != people->end() && p->x == 75 - 57 && p->z == 68 - 34);
			// Each stands at its record's height; zone 580's, put up here too, are far below 579's floor, where the
			// player cannot talk to them.
			const auto records = world.listed(579);
			const auto origin = tables->zones.at(579).origin;
			int below = 0;
			for (const Person &q : *people) {
				if (!records || q.index < kFirstListedIndex) {
					continue;
				}
				const ListedRecord &r = records->at(q.index - std::size_t{kFirstListedIndex});
				PT_CHECK(q.y == (r.person.height - origin.y) * FieldWorld::kTileUnits);
				if (r.zone == 580) {
					++below;
					PT_CHECK(q.y < 0);
				}
			}
			PT_CHECK(below > 0);
		}
		// 581's Cyrus (0x81 while 0x4055 is at most 8) at (85, 70), height 65 of the shared space: a tile over the
		// zone's 64, as the player's ground (tools/harness/distortion_581.py talks to him there).
		script::ScriptState eight;
		PT_CHECK(script::setVariable(eight, 0x4055, 8).has_value());
		auto cyrus = world.people(581, eight);
		PT_CHECK(cyrus.has_value());
		if (cyrus) {
			const auto p = std::ranges::find(*cyrus, std::uint16_t{0x81}, &Person::id);
			PT_CHECK(p != cyrus->end() && p->x == 85 - 74 && p->z == 70 - 32 && p->y == FieldWorld::kTileUnits);
		}
		// The zones' order (distortion-world.md, Lifts): 577's zone below is 579, and 582 has none, so its listed
		// people are its own (tools/harness/distortion_582_walk.py: only Giratina's 0x80 stands in 582).
		auto order = world.listed(582);
		PT_CHECK(order && std::ranges::all_of(*order, [](const ListedRecord &r) { return r.zone == 582; }));
		auto lifted = world.listed(577);
		PT_CHECK(lifted && std::ranges::any_of(*lifted, [](const ListedRecord &r) { return r.zone == 579; }) &&
				 std::ranges::none_of(*lifted, [](const ListedRecord &r) { return r.zone == 578; }));
		auto pit = world.holeAt(579, 76 - 57, 68 - 34);
		PT_CHECK(pit && *pit == kPitValue);
	}
	// The lifts (distortion-world.md, Lifts): 573's down lift 0 at (40, 289, 54), linked to 574's up lift 0; row 0's
	// move (tools/harness/distortion_lift.py).
	PT_CHECK(tables->lifts.size() == 8 && tables->lifts.at(573).size() == 1 && tables->lifts.at(575).size() == 18);
	const Lift &down = tables->lifts.at(573)[0];
	PT_CHECK(down.at == (Tile{40, 289, 54}) && down.kind == LiftKind::Down && down.when == kLiftAlways && down.row == 0);
	PT_CHECK(tables->lifts.at(574)[0].link == down.link && tables->lifts.at(574)[0].kind == LiftKind::Up);
	PT_CHECK(tables->rides.at(0).move == (Tile{0, -32, 0}) && tables->rides.at(0).speed[1] == -0x4000);
	// 580's up lift has condition 9, which 579's down lift's ride sets, and 581's condition 10.
	const auto hasWhen = [&](std::uint16_t zone, std::uint32_t when) {
		return std::ranges::any_of(tables->lifts.at(zone), [&](const Lift &l) { return l.when == when; });
	};
	PT_CHECK(hasWhen(580, 9) && hasWhen(581, 10));
	PT_CHECK(std::ranges::any_of(tables->lifts.at(579), [&](const Lift &l) {
		return l.kind == LiftKind::Down && tables->rides.at(l.row).word == kBitsWord && tables->rides.at(l.row).sets == 9;
	}));
	// The wall walks (distortion-world.md, Wall walks): 577's op 10 down 42 at 1 unit a frame, 579's op 4 up.
	PT_CHECK(tables->walls.size() == 2);
	if (tables->walls.size() == 2) {
		const Op &w10 = tables->sequences.at(tables->walls[0].sequence).at(0);
		const Op &w4 = tables->sequences.at(tables->walls[1].sequence).at(0);
		PT_CHECK(w10.number == 10 && w10.down && w10.axis == 1 && w10.move == (Tile{0, -42, 0}) &&
				 w10.target == -664 << 12 && w10.mid == -21 << 16 && w10.speed[1] == -0x1000);
		PT_CHECK(w4.number == 4 && !w4.down && w4.move == (Tile{0, 42, 0}) && w4.mid == 20 << 16 &&
				 w4.speed[1] == 0x8000);
	}
	std::printf("distortion_test: player's ROM: %zu zones, %zu sequences\n", tables->zones.size(),
				tables->sequences.size());
}

}  // namespace

int main() {
	planes();
	cells();
	walking();
	transitions();
	sequences();
	conditions();
	spots();
	platforms();
	platformRegions();
	people();
	parses();
	saved();
	lifts();
	chainedLift();
	keyedLift();
	walls();
	playersRom();
	return test::finish("distortion_test");
}
