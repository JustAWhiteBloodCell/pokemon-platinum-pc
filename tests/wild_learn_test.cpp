// A move a level brings to a member that knows four (battle.md, A fifth move): wild::learn on the synthetic world.

#include "wild_test.h"

#include "rom_fixture.h"

// Moves 1, 2 and 3 come at levels 5, 5 and 6 to a member that rises from 4 past 6: each waits in turn, the battle or
// its end takes nothing else, a slot takes the move at full PP, and a move given up changes nothing.
void learnsFifth() {
	wild::World w = world();
	w.battle.moves.resize(60, mv(40));
	w.battle.moves[1].pp = 11;
	w.battle.moves[2].pp = 12;
	w.battle.moves[3].pp = 13;
	wild::State s = walker(seedWhere(true));
	s.party = {member(200, 60), member(200, 60)};
	const std::uint16_t species = s.party[0].species;
	w.battle.learnsets[species] = {{1, 33}, {5, 1}, {5, 2}, {6, 3}, {99, 50}};
	Battler &lead = s.party[0];
	lead.level = 7;
	lead.moves = {33, 40, 41, 42};
	lead.pp = {35, 5, 5, 5};
	s.learning = {{0, {5, 1}}};

	PT_CHECK(wild::moveWaiting(s, w.battle) == std::uint16_t{1});
	auto back = wild::load(wild::save(s));
	PT_CHECK(back && *back == s);
	const wild::State asked = s;
	PT_CHECK(!wild::learn(s, w.battle, std::uint8_t{4}) && s == asked);
	PT_CHECK(wild::learn(s, w.battle, std::uint8_t{2}));
	PT_CHECK(s.party[0].moves[2] == 1 && s.party[0].pp[2] == 11 && wild::moveWaiting(s, w.battle) == std::uint16_t{2});
	const Battler before = s.party[0];
	PT_CHECK(wild::learn(s, w.battle, std::nullopt) && s.party[0] == before);
	PT_CHECK(wild::moveWaiting(s, w.battle) == std::uint16_t{3} && s.learning[0].place == (battle::LearnPlace{6, 3}));
	PT_CHECK(wild::learn(s, w.battle, std::uint8_t{0}) && s.party[0].moves[0] == 3 && s.learning.empty());
	PT_CHECK(!wild::moveWaiting(s, w.battle) && !wild::learn(s, w.battle, std::nullopt));

	// In a battle: no choice before the answer; the fighter takes the move too, but not in a slot under Mimic.
	wild::State on = walker(seedWhere(true));
	on.party = {asked.party[0], asked.party[1]};
	PT_CHECK(wild::arrive(on, w, 0, grass, {.hour = 12}));
	on.battle->battlers[0].counters |= battle::kMimickedFirst << 1;
	on.battle->battlers[0].moves[1] = 50;
	on.learning = {{0, {5, 1}}};
	const wild::State waits = on;
	PT_CHECK(!wild::choose(on, w, {}) && on == waits);
	PT_CHECK(wild::learn(on, w.battle, std::uint8_t{1}));
	PT_CHECK(on.party[0].moves[1] == 1 && on.battle->battlers[0].moves[1] == 50);
	PT_CHECK(wild::learn(on, w.battle, std::uint8_t{3}) && on.battle->battlers[0].moves[3] == 2 && on.battle->battlers[0].pp[3] == 12);
	PT_CHECK(wild::learn(on, w.battle, std::nullopt) && wild::choose(on, w, {}));
}
