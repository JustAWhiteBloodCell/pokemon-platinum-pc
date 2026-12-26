// Trainer sight (trainer-sight.md): range, what blocks the line, beaten trainers, a step's tile, and
// how two trainers pair (field_test.cpp runs it).

#include "field_test_parts.h"

namespace {

using sim::Seen;
using sim::Sight;
using sim::SightKind;

// Zone 4's people as the tests place them, by index, tile and facing, with their events' script, sight and range.
sim::Person at(std::uint16_t index, std::int32_t x, std::int32_t z, Facing facing) {
	const formats::Person e = TestSource::sightPeople().at(index);
	sim::Person p;
	p.index = index, p.id = index, p.x = x, p.z = z, p.facing = facing;
	p.script = e.script, p.sight = e.kind, p.range = e.parameter;
	return p;
}

constexpr std::uint16_t kDoubleTrainer = 21;

struct Sighting {
	Run r;
	bool two = false;
	std::optional<Sight> look() {
		const sim::TrainerDoubled doubled = [](std::uint16_t t) -> Result<bool> { return t == kDoubleTrainer; };
		auto s = r.world.sight(r.state, r.scripts, two, doubled);
		PT_CHECK(s.has_value());
		return s ? *s : std::nullopt;
	}
	void player(std::int32_t x, std::int32_t z, Facing facing = Facing::Up, Motion motion = Motion::Stand) {
		r.state.x = x, r.state.z = z, r.state.facing = facing, r.state.motion = motion;
	}
};

Sight one(Seen s) { return Sight{SightKind::One, {s}}; }

}  // namespace

void trainerSight() {
	Sighting t;
	t.r.state = {4, 0, 0, 0, Facing::Up, Motion::Stand, 0, 0, 1};
	t.r.state.people = {at(0, 10, 10, Facing::Down)};
	// Range 4 looking down: 1 to 4 tiles below, in its column.
	t.player(10, 14);
	PT_CHECK(t.look() == one({0, 6, Facing::Down, 4}));
	t.player(10, 11);
	PT_CHECK(t.look() == one({0, 6, Facing::Down, 1}));
	for (auto [x, z] : {std::pair{10, 15}, {11, 14}, {10, 9}, {10, 10}}) {
		t.player(x, z);
		PT_CHECK(!t.look());
	}
	// A step begun onto a seen tile is seen at once; one begun off it is not.
	t.player(10, 15, Facing::Up, Motion::Walk);
	PT_CHECK(t.look() == one({0, 6, Facing::Down, 4}));
	t.player(10, 14, Facing::Right, Motion::Walk);
	PT_CHECK(!t.look());
	// Facing another way it sees nothing below.
	t.r.state.people[0].facing = Facing::Up;
	t.player(10, 12);
	PT_CHECK(!t.look());
	t.r.state.people[0].facing = Facing::Down;
	// Someone between hides the player; someone hidden does not.
	t.r.state.people.push_back(at(4, 10, 12, Facing::Down));
	t.player(10, 13);
	PT_CHECK(!t.look());
	t.r.state.people[1].hidden = true;
	PT_CHECK(t.look() == one({0, 6, Facing::Down, 3}));
	// Beaten: flag 0x550 + its trainer id.
	PT_CHECK(script::setFlag(t.r.scripts, sim::kFirstBeatenFlag + 6, true).has_value());
	PT_CHECK(!t.look());
	PT_CHECK(script::setFlag(t.r.scripts, sim::kFirstBeatenFlag + 6, false).has_value());
	// A wall between, at (5, 28), and one tile short of it.
	t.r.state.people = {at(0, 5, 26, Facing::Down)};
	t.player(5, 29);
	PT_CHECK(!t.look());
	t.player(5, 27);
	PT_CHECK(t.look() == one({0, 6, Facing::Down, 1}));
	// Behaviour 0xFF between; a south wall stops only a line going up into it.
	t.r.state.people = {at(0, 7, 26, Facing::Down)};
	t.player(7, 29);
	PT_CHECK(!t.look());
	t.r.state.people = {at(0, 9, 26, Facing::Down)};
	t.player(9, 29);
	PT_CHECK(t.look() == one({0, 6, Facing::Down, 3}));
	t.r.state.people = {at(0, 9, 31, Facing::Up)};
	t.player(9, 27);
	PT_CHECK(!t.look());
	t.player(9, 29);
	PT_CHECK(t.look() == one({0, 6, Facing::Up, 2}));
	// Ground 1.25 tiles or more from the trainer's height is a step it cannot take; less is not.
	t.r.state.people = {at(0, 5, 20, Facing::Down)};
	t.player(5, 23);
	t.r.state.people[0].y = t.r.state.y = 0x13FFF;
	PT_CHECK(t.look() == one({0, 6, Facing::Down, 3}));
	t.r.state.people[0].y = t.r.state.y = 0x14000;
	PT_CHECK(!t.look());
	// The player's own height (tools/harness/map_block_sight.py): seen level with the trainer and one half tile over or
	// under it, not two, nor on a floor 20 tiles above.
	constexpr std::int32_t kHalf = sim::FieldWorld::kTileUnits / 2;
	t.r.state.people = {at(0, 10, 10, Facing::Down)};
	t.player(10, 13);
	for (const std::int32_t trainer : {0, kHalf}) {
		t.r.state.people[0].y = trainer;
		for (const auto &[halves, seen] : {std::pair{-2, false}, {-1, true}, {0, true}, {1, true}, {2, false}, {40, false}}) {
			t.r.state.y = trainer + halves * kHalf;
			PT_CHECK(t.look().has_value() == seen);
		}
	}
	t.r.state.y = 0;

	// All four ways, up first; and a script of the second range (5000 on).
	t.r.state.people = {at(1, 20, 10, Facing::Down), at(5, 40, 10, Facing::Up)};
	t.player(17, 10);
	PT_CHECK(t.look() == one({1, 11, Facing::Left, 3}));
	t.player(20, 7);
	PT_CHECK(t.look() == one({1, 11, Facing::Up, 3}));
	t.player(38, 10);
	PT_CHECK(!t.look());
	t.r.state.people[1].facing = Facing::Left;
	PT_CHECK(t.look() == one({5, 4, Facing::Left, 2}));

	// Two single trainers seeing one tile: both with two able to fight or the companion, else the first alone.
	t.r.state.people = {at(0, 10, 10, Facing::Down), at(1, 13, 13, Facing::Down)};
	t.player(10, 13);
	const Sight both{SightKind::Two, {{0, 6, Facing::Down, 3}, {1, 11, Facing::Left, 3}}};
	PT_CHECK(t.look() == one({0, 6, Facing::Down, 3}));
	t.two = true;
	PT_CHECK(t.look() == both);
	t.two = false;
	PT_CHECK(script::setFlag(t.r.scripts, sim::kCompanionFlag, true).has_value());
	PT_CHECK(t.look() == both);
	PT_CHECK(script::setFlag(t.r.scripts, sim::kCompanionFlag, false).has_value());

	// A double trainer: its partner comes with its distance and direction, only with two; else no one is seen.
	t.r.state.people = {at(2, 10, 20, Facing::Right), at(3, 30, 20, Facing::Up)};
	t.player(12, 20);
	PT_CHECK(!t.look());
	t.two = true;
	PT_CHECK((t.look() == Sight{SightKind::Double, {{2, kDoubleTrainer, Facing::Right, 2},
													{3, kDoubleTrainer, Facing::Right, 2}}}));
	// No partner is an error.
	t.r.state.people.pop_back();
	t.r.state.people.push_back(at(3, 30, 20, Facing::Up));
	t.r.state.people.back().hidden = true;
	PT_CHECK(!t.r.world.sight(t.r.state, t.r.scripts, true, [](std::uint16_t) -> Result<bool> { return true; }));

	// A person 108 kept from another zone sees with what it brought: its index is not one of this zone's events.
	t.r.state.people = {at(0, 10, 10, Facing::Down)};
	t.r.state.people[0].index = 40;
	t.player(10, 12);
	PT_CHECK(t.look() == one({40, 6, Facing::Down, 2}));

	// A person who sees the player with a script that names no trainer is an error.
	t.r.state.people = {at(6, 10, 10, Facing::Down)};
	t.player(10, 11);
	PT_CHECK(!t.r.world.sight(t.r.state, t.r.scripts, false, [](std::uint16_t) -> Result<bool> { return false; }));
}

// The approach (trainer-sight.md, The approach): the trainer faces the player, the "!" shows, it walks distance - 1
// tiles, then the player turns to face it and its movement code is 0. Saved and loaded whole.
void trainerApproach() {
	FieldState s{4, 10, 13, 0, Facing::Left, Motion::Stand, 0, 0, 1};
	s.people = {at(0, 10, 10, Facing::Left)};
	s.people[0].movement = 15;
	sim::startApproach(s, sim::Approach{0, 0, Facing::Down, 0, true, 0}, 3);
	PT_CHECK(s.approaches.size() == 1 && s.approaches[0].steps == 2);
	std::vector<std::uint8_t> ended;
	const auto frame = [&] { ended = sim::playApproaches(s); };
	frame();
	PT_CHECK(s.people[0].facing == Facing::Down && !sim::emoting(s, s.approaches[0]));
	while (s.approaches[0].elapsed < sim::kEmoteFrom)
		frame();
	PT_CHECK(sim::emoting(s, s.approaches[0]));
	while (s.approaches[0].elapsed < sim::kEmoteTo)
		frame();
	PT_CHECK(!sim::emoting(s, s.approaches[0]) && s.people[0].motion == Motion::Stand);
	// Halfway: saved and loaded, it goes on the same.
	auto loaded = sim::load(sim::save(s));
	PT_CHECK(loaded.has_value() && *loaded == s);
	while (s.approaches[0].elapsed < sim::kApproachWalkFrom)
		frame();
	PT_CHECK(s.people[0].motion == Motion::Walk && s.people[0].z == 10);
	while (s.approaches[0].elapsed < sim::kApproachWalkFrom + sim::kApproachStepFrames)
		frame();
	PT_CHECK(s.people[0].z == 11 && s.people[0].motion == Motion::Walk && s.people[0].frame == 0);
	while (s.approaches[0].elapsed < sim::kApproachWalkFrom + 2 * sim::kApproachStepFrames)
		frame();
	PT_CHECK(s.people[0].z == 12 && s.people[0].motion == Motion::Stand);
	while (s.approaches[0].elapsed + 1 < sim::kApproachTurnFrom + 2 * sim::kApproachStepFrames)
		frame();
	PT_CHECK(ended.empty() && s.facing == Facing::Left);
	frame();
	PT_CHECK((ended == std::vector<std::uint8_t>{0}) && s.approaches.empty());
	PT_CHECK(s.facing == Facing::Up && s.people[0].movement == 0 && s.people[0].z == 12);

	// Distance 1: no step; a second slot that does not turn the player.
	s.facing = Facing::Left;
	sim::startApproach(s, sim::Approach{0, 1, Facing::Down, 0, false, 0}, 1);
	for (std::uint32_t k = 1; k < sim::kApproachTurnFrom; ++k)
		frame();
	PT_CHECK(ended.empty() && s.people[0].z == 12);
	frame();
	PT_CHECK((ended == std::vector<std::uint8_t>{1}) && s.facing == Facing::Left);

	// A hidden trainer (movement 0x33): under its tile until its approach; it rises with no "!", hops, and the rest
	// comes kEmoteTo - kRiseTo frames sooner. Then it stays out.
	s.people[0].movement = sim::kFirstHiddenMovement;
	s.facing = Facing::Left;
	PT_CHECK(sim::riseOf(s, s.people[0]) == -sim::kHiddenDepth && sim::coverOf(s, s.people[0]) == 0);
	sim::startApproach(s, sim::Approach{0, 0, Facing::Down, 0, true, 0}, 1);
	std::vector<std::int32_t> rise;
	for (std::uint32_t k = 1; k <= sim::kRiseTo; ++k) {
		frame();
		PT_CHECK(!sim::emoting(s, s.approaches[0]));
		rise.push_back(sim::riseOf(s, s.people[0]));
		// Its cover stays until the rise starts.
		PT_CHECK(sim::coverOf(s, s.people[0]).has_value() == (k < sim::kRiseFrom));
	}
	const std::vector<std::int32_t> hop{-0x20000, -0x20000, 0, 0, 0x4000, 0x4000, 0x8000, 0x8000, 0xB000, 0xB000,
										0xC000,   0xC000,   0xB000, 0xB000, 0x9000, 0x9000, 0x6000, 0x6000, 0};
	PT_CHECK(rise == hop);
	constexpr std::uint32_t kHiddenTurn = sim::kApproachTurnFrom - (sim::kEmoteTo - sim::kRiseTo);
	while (s.approaches[0].elapsed + 1 < kHiddenTurn)
		frame();
	PT_CHECK(ended.empty());
	frame();
	PT_CHECK((ended == std::vector<std::uint8_t>{0}) && s.facing == Facing::Up && s.people[0].movement == 0);
	PT_CHECK(sim::riseOf(s, s.people[0]) == 0 && !sim::coverOf(s, s.people[0]));

	// A load refuses an approach of a person not present, or two in one slot.
	FieldState bad = s;
	bad.approaches = {sim::Approach{7, 0, Facing::Down, 0, true, 0}};
	PT_CHECK(!sim::load(sim::save(bad)).has_value());
	bad.approaches = {sim::Approach{0, 0, Facing::Down, 0, true, 0}, sim::Approach{0, 0, Facing::Up, 0, true, 0}};
	PT_CHECK(!sim::load(sim::save(bad)).has_value());
}
