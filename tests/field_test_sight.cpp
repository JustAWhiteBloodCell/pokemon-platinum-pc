// Trainer sight (field-movement.md, Trainer sight): range, what blocks the line, beaten trainers, a step's tile, and
// how two trainers pair (field_test.cpp runs it).

#include "field_test_parts.h"

namespace {

using sim::Seen;
using sim::Sight;
using sim::SightKind;

// Zone 4's people as the tests place them: by index, tile and facing; the rest are hidden.
sim::Person at(std::uint16_t index, std::int32_t x, std::int32_t z, Facing facing) {
	sim::Person p;
	p.index = index, p.id = index, p.x = x, p.z = z, p.facing = facing;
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
	t.r.state.people[0].y = 0x13FFF;
	PT_CHECK(t.look() == one({0, 6, Facing::Down, 3}));
	t.r.state.people[0].y = 0x14000;
	PT_CHECK(!t.look());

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

	// Two single trainers seeing one tile: the first in order alone, or both with two able to fight or the companion.
	t.r.state.people = {at(0, 10, 10, Facing::Down), at(1, 13, 13, Facing::Down)};
	t.player(10, 13);
	PT_CHECK(t.look() == one({0, 6, Facing::Down, 3}));
	t.two = true;
	PT_CHECK((t.look() == Sight{SightKind::Two, {{0, 6, Facing::Down, 3}, {1, 11, Facing::Left, 3}}}));
	t.two = false;
	PT_CHECK(script::setFlag(t.r.scripts, sim::kCompanionFlag, true).has_value());
	PT_CHECK(t.look()->kind == SightKind::Two);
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

	// A person who sees the player with a script that names no trainer is an error.
	t.r.state.people = {at(6, 10, 10, Facing::Down)};
	t.player(10, 11);
	PT_CHECK(!t.r.world.sight(t.r.state, t.r.scripts, false, [](std::uint16_t) -> Result<bool> { return false; }));
}
