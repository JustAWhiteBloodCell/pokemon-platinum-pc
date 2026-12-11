// Wild encounters on the field up to the battle's end (src/sim/wild.h) on a synthetic world built here: which tiles
// draw, the battle a passing step starts and the seed it starts from, the turns, the return of HP and PP to the party,
// refusals, and the state's save and load. With PT_ROM and PT_WILD_WALK set (tools/harness/battle_walk.py writes the
// file), each recorded walk in the game's grass is replayed from the ROM's own world: the same step starts the battle,
// with the same wild Pokémon, and the first turn ends the same.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "rom/rom.h"
#include "rom_fixture.h"
#include "sim/wild.h"

using namespace pt;
using namespace pt::sim;
using battle::Battler;

namespace {

formats::move::Move mv(std::uint8_t power) {
	formats::move::Move m;
	m.kind = 0;
	m.power = power;
	m.accuracy = 100;
	m.pp = 30;
	return m;
}

constexpr std::uint8_t grass = 0x02, water = 0x10, plain = 0x00;

wild::World world() {
	wild::World w;
	w.tiles[grass] = wild::encounterBit;
	w.tiles[water] = wild::encounterBit | wild::waterBit;
	w.zoneRecords = {0, formats::Zone::noEncounters};
	formats::EncounterRecord r;
	r.grassRate = 30;
	for (std::size_t i = 0; i < r.grass.size(); ++i) {
		r.grass[i] = {3, 2};
	}
	r.day = {2, 2};
	w.records = {r};
	battle::Data &d = w.battle;
	d.moves.resize(40);
	d.moves[10] = mv(40);
	d.moves[33] = mv(35);
	d.types.split = 3;
	d.species.resize(3);
	d.learnsets.resize(3);
	d.species[1].types = {1, 1};
	d.species[2].baseStats = {20, 20, 20, 20, 20, 20};
	d.species[2].types = {0, 0};
	d.species[2].experienceYield = 50;
	d.learnsets[2] = {{1, 33}};
	formats::ExperienceTable table{};
	for (std::size_t l = 2; l <= 100; ++l)
		table[l] = static_cast<std::uint32_t>(1000 * l);
	d.growth = {table};
	d.lossRates = {2, 4, 6, 9, 12, 16, 20, 25, 30};
	w.respawns = {{414, 8, 8, 411, 116, 886, true}, {420, 8, 6, 418, 177, 843, true}, {393, 8, 6, 392, 306, 910, false}};
	return w;
}

Battler member(std::uint16_t attack, std::uint16_t hp) {
	Battler b;
	b.species = 1;
	b.level = 20;
	b.attack = b.spAttack = attack;
	b.defence = b.spDefence = 40;
	b.speed = 60;
	b.hp = b.maxHp = hp;
	b.moves = {10, 0, 0, 0};
	b.pp = {30, 0, 0, 0};
	return b;
}

std::uint32_t bucket(std::uint16_t v) {
	return v / 656u;
}

// A field seed whose two rate checks pass (`pass`) or whose first fails, found by the rule written out here.
std::uint32_t seedWhere(bool pass) {
	for (std::uint32_t s = 1;; ++s) {
		Lcg r{s};
		const bool first = bucket(r.next()) < 30, second = bucket(r.next()) < 30;
		if (pass ? first && second : !first) {
			return s;
		}
	}
}

wild::State walker(std::uint32_t seed) {
	wild::State s;
	s.field.state = seed;
	s.steps = 5;
	s.party = {member(200, 60)};
	return s;
}

// A repel (field-menus.md, Repel): its count loses a step at a time and says so when it ends; while it works, a wild
// Pokémon below the lead's level is kept off after its draws, one of the lead's level is met, and a fainted first
// member is not the lead. The count is saved.
void repel() {
	const wild::World w = world();
	wild::State s = walker(seedWhere(true));
	s.repel = 2;
	PT_CHECK(!wild::repelStep(s) && s.repel == 1 && wild::repelStep(s) && s.repel == 0 && !wild::repelStep(s));
	PT_CHECK(wild::load(wild::save(walker(1))) == walker(1));
	wild::State kept = walker(seedWhere(true));
	kept.repel = 1;
	PT_CHECK(wild::load(wild::save(kept)) == kept);
	const wild::State before = kept;
	auto r = wild::arrive(kept, w, 0, grass, 12);  // the wild level 3, the lead's 20
	Lcg three{seedWhere(true)};
	for (int i = 0; i < 3; ++i)
		three.next();
	PT_CHECK(r && !*r && !kept.battle && kept.field == three && kept.repel == before.repel);
	wild::State low = before;
	low.party[0].level = 3;
	r = wild::arrive(low, w, 0, grass, 12);
	PT_CHECK(r && *r && low.battle);
	wild::State fainted = before;
	fainted.party.insert(fainted.party.begin(), fainted.party[0]);
	fainted.party[0].level = 3;
	fainted.party[0].hp = 0;
	r = wild::arrive(fainted, w, 0, grass, 12);
	PT_CHECK(r && !*r && !fainted.battle);
}

void tiles() {
	const wild::World w = world();
	wild::State s = walker(seedWhere(true));
	const wild::State before = s;
	auto r = wild::arrive(s, w, 0, plain, 12);
	PT_CHECK(r && !*r && s == before);
	PT_CHECK(!wild::arrive(s, w, 0, water, 12) && s == before);
	r = wild::arrive(s, w, 1, grass, 12);  // a zone without wild Pokémon
	PT_CHECK(r && !*r && s == before);
	PT_CHECK(!wild::arrive(s, w, 2, grass, 12) && s == before);  // past the zone table
	wild::State nobody = before;
	nobody.party[0].hp = 0;
	r = wild::arrive(nobody, w, 0, grass, 12);
	PT_CHECK(r && !*r && nobody.field == before.field);
	PT_CHECK(!wild::arrive(s, w, 0, grass, 7) && s == before);  // an hour whose species are not measured
}

void meeting() {
	const wild::World w = world();
	wild::State s = walker(seedWhere(false));
	auto r = wild::arrive(s, w, 0, grass, 12);
	Lcg one{seedWhere(false)};
	one.next();  // the first rate check fails, and the second is not drawn
	PT_CHECK(r && !*r && !s.battle && s.field == one);

	s = walker(seedWhere(true));
	r = wild::arrive(s, w, 0, grass, 12);
	PT_CHECK(r && *r && s.battle && s.steps == 0);
	if (!s.battle)
		return;
	// Three draws for the rule and the slot, then the wild Pokémon's own, from the same generator.
	Lcg field{seedWhere(true)};
	for (int i = 0; i < 3; ++i)
		field.next();
	auto enemy = battle::wildPokemon(field, 2, 3, w.battle);
	PT_CHECK(enemy && s.battle->battlers[1] == *enemy && s.field == field);
	// Unpinned, the battle starts from the field generator's state, then its six opening draws.
	Lcg battleRng{field.state};
	for (int i = 0; i < 6; ++i)
		battleRng.next();
	PT_CHECK(s.battle->rng == battleRng && s.battle->kind == battle::Kind::Wild && s.battle->criticals);
	PT_CHECK(s.battle->battlers[0].types == (std::array<std::uint8_t, 2>{1, 1}) && s.fighting == 0);
	PT_CHECK(!wild::arrive(s, w, 0, grass, 12));  // no field step during a battle

	wild::State pinned = walker(seedWhere(true));
	pinned.battleSeed = 0x310CFF19;
	PT_CHECK(wild::arrive(pinned, w, 0, grass, 12) && pinned.battle && !pinned.battleSeed);
	Lcg fromPin{0x310CFF19};
	for (int i = 0; i < 6; ++i)
		fromPin.next();
	PT_CHECK(pinned.battle && pinned.battle->rng == fromPin);
}

// Sweet Scent: on grass the slot draw alone starts a battle where a step's rate check would fail; elsewhere nothing.
void sweetScent() {
	const wild::World w = world();
	wild::State s = walker(seedWhere(false));
	s.steps = 2;  // below 5 a step would also draw the first-steps gate
	auto r = wild::scent(s, w, 0, grass, 12);
	PT_CHECK(r && *r && s.battle && s.steps == 0);
	if (!s.battle)
		return;
	Lcg field{seedWhere(false)};
	field.next();  // the slot
	auto enemy = battle::wildPokemon(field, 2, 3, w.battle);
	PT_CHECK(enemy && s.battle->battlers[1] == *enemy && s.field == field);
	PT_CHECK(!wild::scent(s, w, 0, grass, 12));  // not during a battle

	const wild::State before = walker(seedWhere(false));
	wild::State t = before;
	for (const auto &[zone, tile] : {std::pair<std::uint16_t, std::uint8_t>{0, plain}, {1, grass}}) {
		r = wild::scent(t, w, zone, tile, 12);
		PT_CHECK(r && !*r && t == before);
	}
	PT_CHECK(!wild::scent(t, w, 0, water, 12) && !wild::scent(t, w, 0, grass, 7) && t == before);
	wild::World none = w;
	none.records[0]->grassRate = 0;
	r = wild::scent(t, none, 0, grass, 12);
	PT_CHECK(r && !*r && t == before);
	t.party[0].hp = 0;
	r = wild::scent(t, w, 0, grass, 12);
	PT_CHECK(r && !*r && !t.battle);
}

// Turns with move slot 0 until the battle ends; how many were played.
int fight(wild::State &s, const wild::World &w) {
	int turns = 0;
	while (s.battle && turns < 50) {
		auto t = wild::choose(s, w, {});
		PT_CHECK(t.has_value());
		if (!t)
			return turns;
		++turns;
	}
	return turns;
}

void turnsAndReturn() {
	const wild::World w = world();
	wild::State s = walker(seedWhere(true));
	PT_CHECK(wild::arrive(s, w, 0, grass, 12));
	const wild::State before = s;

	// Faster than the foe, the player gets away at once: the battle ends ran, HP and PP back in the party.
	wild::State away = s;
	away.battle->battlers[0].speed = away.battle->battlers[1].speed + 1;
	away.battle->battlers[0].pp[0] = 7;
	PT_CHECK(wild::choose(away, w, {.kind = wild::Choice::Kind::Run}));
	PT_CHECK(!away.battle && away.last == wild::Outcome::Ran && away.party[0].pp[0] == 7);
	auto reloaded = wild::load(wild::save(away));
	PT_CHECK(reloaded && *reloaded == away);

	const int turns = fight(s, w);
	PT_CHECK(!s.battle && s.last == wild::Outcome::Won);
	// The win's experience (battle::gain) goes to the fighter's party entry.
	PT_CHECK(s.party[0].experience == before.party[0].experience + 50u * before.battle->battlers[1].level / 7);
	PT_CHECK(s.party[0].pp[0] == 30 - turns && s.party[0].hp <= 60 && s.party[0].stages == before.party[0].stages);
	PT_CHECK(!wild::choose(s, w, {}));  // no battle on

	// A weak fighter loses: alone, the battle ends lost with its HP at 0.
	wild::State weak = walker(seedWhere(true));
	weak.party = {member(1, 1)};
	weak.money = 3500;
	weak.badges = 0x03;
	PT_CHECK(wild::arrive(weak, w, 0, grass, 12));
	wild::State lost = weak;
	std::uint32_t paid = 0;
	for (int i = 0; i < 20 && lost.battle; ++i) {
		auto t = wild::choose(lost, w, {});
		PT_CHECK(t.has_value());
		if (!t)
			break;
		paid = t->moneyLost;
	}
	PT_CHECK(!lost.battle && lost.last == wild::Outcome::Lost && lost.party[0].hp == 0);
	PT_CHECK(paid == 6u * 4 * 20 && lost.money == 3500 - paid);  // two badges' rate, level 20
	weak.money = 100;
	fight(weak, w);
	PT_CHECK(!weak.battle && weak.last == wild::Outcome::Lost && weak.money == 0);  // no more than the player has

	// With another able to fight, the battle waits for a switch: a move, a switch to the fainted one or to nobody is
	// refused; the newcomer then wins, and the experience goes to it alone, the fainted one having none.
	wild::State two = walker(seedWhere(true));
	two.party = {member(1, 1), member(200, 60)};
	PT_CHECK(wild::arrive(two, w, 0, grass, 12));
	for (int i = 0; i < 10 && !wild::waiting(two); ++i)
		PT_CHECK(wild::choose(two, w, {}));
	PT_CHECK(wild::waiting(two) && two.party[0].hp == 0);
	const wild::State waited = two;
	PT_CHECK(!wild::choose(two, w, {}) && two == waited);
	PT_CHECK(!wild::choose(two, w, {.kind = wild::Choice::Kind::Run}) && two == waited);
	PT_CHECK(!wild::choose(two, w, {.kind = wild::Choice::Kind::Switch, .member = 0}) && two == waited);
	PT_CHECK(!wild::choose(two, w, {.kind = wild::Choice::Kind::Switch, .member = 2}) && two == waited);
	auto sent = wild::choose(two, w, {.kind = wild::Choice::Kind::Switch, .member = 1});
	const Battler &in = two.battle->battlers[0];
	PT_CHECK(sent && !wild::waiting(two) && two.fighting == 1 && in.species == two.party[1].species && in.hp == two.party[1].hp && in.pp == two.party[1].pp);
	Lcg pass{waited.battle->rng.state};
	pass.next();
	pass.next();
	PT_CHECK(two.battle && two.battle->rng.state == pass.state);  // the newcomer's ability pass draws a pair
	auto twoBack = wild::load(wild::save(two));
	PT_CHECK(twoBack && *twoBack == two);
	const std::uint32_t twoExp = two.party[1].experience;
	fight(two, w);
	PT_CHECK(!two.battle && two.last == wild::Outcome::Won && two.party[0].experience == waited.party[0].experience);
	PT_CHECK(two.party[1].experience == twoExp + 50u * before.battle->battlers[1].level / 7);

	// A switch as the turn's action: both members fought, so the win's experience is split between them.
	wild::State pair = walker(seedWhere(true));
	pair.party = {member(200, 60), member(200, 60)};
	PT_CHECK(wild::arrive(pair, w, 0, grass, 12));
	const std::uint32_t foeLevel = pair.battle->battlers[1].level;
	auto swapped = wild::choose(pair, w, {.kind = wild::Choice::Kind::Switch, .member = 1});
	PT_CHECK(swapped && pair.battle && pair.fighting == 1 && pair.participants == 3);
	PT_CHECK(!wild::choose(pair, w, {.kind = wild::Choice::Kind::Switch, .member = 1}));  // already out
	std::vector<battle::Turn::MemberGain> gains;
	for (int i = 0; i < 20 && pair.battle; ++i) {
		auto t = wild::choose(pair, w, {});
		PT_CHECK(t.has_value());
		if (!t)
			break;
		gains = t->gains;
	}
	PT_CHECK(!pair.battle && pair.last == wild::Outcome::Won && gains.size() == 2);
	const std::uint32_t half = 50u * foeLevel / 7 / 2;
	PT_CHECK(pair.party[0].experience == half && pair.party[1].experience == half);
}

void trainers() {
	wild::World w = world();
	w.battle.trainers.resize(4);
	w.battle.parties.resize(4);
	w.battle.classGenders = {0, 0, 1};
	w.battle.trainers[1].trainerClass = 2;
	w.battle.trainers[1].aiFlags = 1;
	formats::trainer::Member m;
	m.level = 3;
	m.species = 2;
	w.battle.parties[1] = {m};
	w.battle.trainers[2] = w.battle.trainers[1];
	w.battle.parties[2] = {m, m};
	w.battle.trainers[3] = w.battle.trainers[1];
	w.battle.trainers[3].battleKind = 2;
	w.battle.parties[3] = {m};
	w.battle.prizeRates = {0, 0, 25};
	wild::State s = walker(1);
	s.money = 999800;
	s.battleSeed = 0x310CFF19;
	const wild::State before = s;
	PT_CHECK(!wild::beginTrainer(s, w, {.enemy1 = 1, .enemy2 = 2}) && s == before);
	PT_CHECK(!wild::beginTrainer(s, w, {.enemy1 = 1, .partner = 2}) && s == before);
	PT_CHECK(!wild::beginTrainer(s, w, {.enemy1 = 3}) && !wild::beginTrainer(s, w, {.enemy1 = 0}) && s == before);
	PT_CHECK(!wild::beginTrainer(s, w, {.enemy1 = 9}) && s == before);
	PT_CHECK(wild::beginTrainer(s, w, {.enemy1 = 1}) && s.battle && s.trainer == 1);
	if (!s.battle)
		return;
	const wild::State fighting = s;
	PT_CHECK(!wild::choose(s, w, {.kind = wild::Choice::Kind::Run}) && s == fighting);  // no running from a trainer
	auto party = battle::trainerParty(1, w.battle);
	PT_CHECK(party && s.battle->battlers[1] == party->front() && s.battle->kind == battle::Kind::Trainer);
	PT_CHECK(s.battle->aiFlags == 1 && !s.battle->criticals && !s.battleSeed && s.field == before.field);
	if (party) {
		const std::uint16_t sp = party->front().species;
		PT_CHECK((s.dexSeen[(sp - 1u) / 8] >> ((sp - 1u) % 8) & 1) == 1 && s.dexCaught == before.dexCaught);
	}
	PT_CHECK(!wild::beginTrainer(s, w, {.enemy1 = 1}));
	std::uint32_t prize = 0;
	for (int i = 0; i < 20 && s.battle; ++i) {
		auto t = wild::choose(s, w, {});
		PT_CHECK(t.has_value());
		if (!t)
			break;
		prize = t->prize;
	}
	PT_CHECK(!s.battle && s.last == wild::Outcome::Won && s.trainer == 0);
	PT_CHECK(prize == 25u * 4 * 3 && s.money == 999999);  // the class's rate × 4 × level 3, money stops at 999,999
	// A trainer with a second Pokémon: when the first faints, the experience is given and the second comes in; the
	// battle is won when it faints too.
	wild::State two = walker(1);
	PT_CHECK(wild::beginTrainer(two, w, {.enemy1 = 2}));
	PT_CHECK(two.battle && two.battle->reserves == 1);
	const std::uint32_t exp0 = two.party[0].experience;
	bool second = false;
	for (int i = 0; i < 40 && two.battle; ++i) {
		PT_CHECK(wild::choose(two, w, {}));
		if (two.battle && two.enemyMember == 1 && !second) {
			second = true;
			PT_CHECK(two.battle->battlers[1].hp == two.battle->battlers[1].maxHp && two.party[0].experience > exp0);
			PT_CHECK(two.battle->reserves == 0 && two.battle->enemyMember == 1);
			auto back = wild::load(wild::save(two));
			PT_CHECK(back && *back == two);
		}
	}
	PT_CHECK(second && !two.battle && two.last == wild::Outcome::Won && two.enemyMember == 0);
	// SHIFT (battle.md, Battle style): after the send-in the battle asks whether to switch; a switch then is free and
	// draws nothing. With nobody else able to fight, it does not ask.
	wild::State lone = walker(1);
	PT_CHECK(wild::beginTrainer(lone, w, {.enemy1 = 2, .shift = true}) && lone.shift);
	for (int i = 0; i < 40 && lone.battle && lone.enemyMember == 0; ++i) {
		PT_CHECK(wild::choose(lone, w, {}));
	}
	PT_CHECK(lone.battle && lone.enemyMember == 1 && !lone.switchOffered);
	for (const bool yes : {false, true}) {
		wild::State st = walker(1);
		st.party.push_back(member(5, 5));
		PT_CHECK(wild::beginTrainer(st, w, {.enemy1 = 2, .shift = true}));
		for (int i = 0; i < 40 && st.battle && !st.switchOffered; ++i) {
			PT_CHECK(wild::choose(st, w, {}));
		}
		PT_CHECK(st.switchOffered && st.enemyMember == 1);
		if (!st.switchOffered) {
			continue;
		}
		const wild::State asked = st;
		PT_CHECK(!wild::choose(st, w, {}) && st == asked);  // the question first
		PT_CHECK(!wild::answer(st, w, 0) && !wild::answer(st, w, 2) && st == asked);  // out, no member
		auto back = wild::load(wild::save(st));
		PT_CHECK(back && *back == st);
		PT_CHECK(wild::answer(st, w, yes ? std::optional<std::uint8_t>{1} : std::nullopt));
		PT_CHECK(!st.switchOffered && st.battle->rng == asked.battle->rng && st.fighting == (yes ? 1 : 0));
		if (yes) {
			PT_CHECK(st.battle->battlers[0].hp == st.party[1].hp && st.participants == 3);
			PT_CHECK(st.party[0].hp == asked.battle->battlers[0].hp && st.battle->battlers[1] == asked.battle->battlers[1]);
		}
		PT_CHECK(!wild::answer(st, w, std::nullopt) && wild::choose(st, w, {}));
	}
	// Three: each next one is picked by battle::nextMember from those left, and all three faint before the win.
	w.battle.parties[2] = {m, m, m};
	wild::State three = walker(1);
	PT_CHECK(wild::beginTrainer(three, w, {.enemy1 = 2}));
	PT_CHECK(three.battle && three.battle->reserves == 2);
	std::uint8_t seen = 0;
	for (int i = 0; i < 60 && three.battle; ++i) {
		PT_CHECK(wild::choose(three, w, {}));
		seen = static_cast<std::uint8_t>(seen | 1u << three.enemyMember);
	}
	PT_CHECK(!three.battle && three.last == wild::Outcome::Won && seen == 7);
	// The same with the player's Pokémon a point short of level 21: it rises at the first faint, and the
	// battle goes on with the risen fighter out as the next is picked (battle.md, The trainer's next
	// Pokémon).
	wild::State rising = walker(1);
	rising.party[0].experience = w.battle.growth[0][21] - 1;
	PT_CHECK(wild::beginTrainer(rising, w, {.enemy1 = 2}));
	for (int i = 0; i < 60 && rising.battle && rising.battle->reserves == 2; ++i) {
		PT_CHECK(wild::choose(rising, w, {}));
	}
	PT_CHECK(rising.battle && rising.battle->reserves == 1 && rising.party[0].level == 21 &&
	         rising.battle->battlers[0].level == 21);
}

// A trainer's Roar at the player in a single battle (battle-moves.md, Roar and Whirlwind): the battle holds
// the party's other members able to fight; the one Roar brings in fights on, and the one sent out keeps its
// HP.
void roared() {
	wild::World w = world();
	constexpr std::uint16_t kRoarMove = 46;
	constexpr std::int8_t kRoarPriority = -6;
	w.battle.moves.resize(kRoarMove + 1);
	w.battle.moves[kRoarMove] = mv(0);
	w.battle.moves[kRoarMove].kind = 2;
	w.battle.moves[kRoarMove].effect = battle::raw(battle::Effect::Roar);
	w.battle.moves[kRoarMove].priority = kRoarPriority;
	w.battle.trainers.resize(2);
	w.battle.parties.resize(2);
	w.battle.classGenders = {0, 0, 1};
	w.battle.trainers[1].trainerClass = 2;
	formats::trainer::Member m;
	m.level = 3;
	m.species = 2;
	w.battle.parties[1] = {m};
	w.battle.prizeRates = {0, 0, 25};
	wild::State s = walker(1);
	s.party = {member(1, 60), member(1, 50)};
	s.party[1].species = 2;
	s.battleSeed = 0x310CFF19;
	PT_CHECK(wild::beginTrainer(s, w, {.enemy1 = 1}) && s.battle);
	if (!s.battle)
		return;
	s.battle->battlers[1].moves = {kRoarMove, 0, 0, 0};
	s.battle->battlers[1].pp = {20, 0, 0, 0};
	for (int i = 0; i < 10 && s.battle && s.fighting == 0; ++i) {
		PT_CHECK(wild::choose(s, w, {}));
	}
	PT_CHECK(s.battle && s.fighting == 1 && s.battle->battlers[0].species == 2);
	PT_CHECK(s.battle && s.battle->playerMember == 1);
	PT_CHECK(s.party[0].hp == s.battle->playerBench[0].hp && s.party[0].pp == s.battle->playerBench[0].pp);
	PT_CHECK((s.participants & 3) == 3);
	auto back = wild::load(wild::save(s));
	PT_CHECK(back && *back == s);
}

// Where a loss wakes the player, and entering a zone that changes it.
void respawns() {
	const wild::World w = world();
	wild::State s;
	auto home = wild::respawnOf(s, w);
	PT_CHECK(home && home->zone == 414 && home->x == 8 && home->z == 8);
	wild::entered(s, w, 420);
	PT_CHECK(s.respawn == 2);
	wild::entered(s, w, 393);  // not allowed
	wild::entered(s, w, 342);  // no entry
	PT_CHECK(s.respawn == 2);
	wild::entered(s, w, 414);
	PT_CHECK(s.respawn == 1);
	for (const std::uint16_t bad : {std::uint16_t{0}, std::uint16_t{4}}) {
		s.respawn = bad;
		PT_CHECK(!wild::respawnOf(s, w));
	}
}

void saveAndLoad() {
	const wild::World w = world();
	wild::State s = walker(seedWhere(true));
	s.party.push_back(member(5, 5));
	PT_CHECK(wild::arrive(s, w, 0, grass, 12));
	s.battleSeed = 0x1234;
	s.last = wild::Outcome::Lost;
	s.trainerId = 0xC8CE7175;
	s.party[0].nickname = {0x13E, 0xFFFF};
	s.party[0].trainerId = 0xC8CE7175;
	s.money = 123456;
	s.badges = 0x81;
	s.respawn = 7;
	s.bag[0] = {{17, 21}, {17, 4}};
	s.bag[7] = {{428, 1}};
	s.currentBox = 5;
	s.boxFilled[0] = s.boxFilled[539] = true;
	s.boxed = {{539, s.party[0]}};
	s.caught = {{0x1234, 4, 16, 2, 5}, {0x5678, 1, 17, std::nullopt, 9}};
	s.dexCaught[49] = 0x08;
	s.dexSeen[63] = 0x80;
	s.battlePlace = 16;
	s.battleTerrain = 2;
	const auto bytes = wild::save(s);
	auto back = wild::load(bytes);
	PT_CHECK(back && *back == s);
	wild::State none;
	auto empty = wild::load(wild::save(none));
	PT_CHECK(empty && *empty == none);
	for (std::size_t n = 0; n < bytes.size(); ++n) {
		PT_CHECK(!wild::load(std::span(bytes).first(n)));
	}
	for (std::size_t at : {std::size_t{4}, std::size_t{9}, bytes.size() / 2, bytes.size() - 1}) {
		auto bad = bytes;
		bad[at] ^= 0x10;
		PT_CHECK(!wild::load(bad));
	}
	wild::State full;
	full.bag[2].assign(formats::pocketSlots[2] + 1, {4, 1});  // one more than the Poké Balls pocket holds
	PT_CHECK(!wild::load(wild::save(full)));
	wild::State unfilled;
	unfilled.boxed = {{4, {}}};  // a catch in a slot not marked filled
	PT_CHECK(!wild::load(wild::save(unfilled)));
	unfilled.boxFilled[4] = true;
	PT_CHECK(wild::load(wild::save(unfilled)));
	unfilled.boxed.push_back(unfilled.boxed[0]);
	PT_CHECK(!wild::load(wild::save(unfilled)));
	wild::State farBox;
	farBox.currentBox = 18;
	PT_CHECK(!wild::load(wild::save(farBox)));
}

// Balls from the bag (battle.md, Catching): usable's refusals, one ball taken a throw, and a catch that ends
// the battle with the wild Pokémon in the party as the player's, or in a box when the party is full. The
// Great Marsh's battle (battle.md, The Great Marsh's battle): beginMarsh starts it with the visit's balls and
// the wild Pokémon's first flee test; its menu takes only a ball, bait, mud or a run; a catch is a Safari
// Ball's.
void marsh() {
	wild::World w = world();
	wild::State s = walker(seedWhere(true));
	auto r = wild::beginMarsh(s, w, 0, grass, 12, 3);
	PT_CHECK(r && *r && s.battle && s.battle->marsh && s.battle->balls == 3);
	if (!s.battle)
		return;
	wild::State normal = walker(seedWhere(true));
	PT_CHECK(wild::arrive(normal, w, 0, grass, 12) && normal.battle && !normal.battle->marsh);
	if (!normal.battle)
		return;
	Lcg fleeTest = normal.battle->rng;  // as arrive's start, then one draw
	fleeTest.next();
	PT_CHECK(s.battle->rng == fleeTest && s.battle->marshCatch == battle::kMarshStart);
	const wild::State before = s;
	PT_CHECK(!wild::choose(s, w, {.kind = wild::Choice::Kind::Move}) && s == before);
	const wild::Choice pokeBall{.kind = wild::Choice::Kind::Item, .item = battle::kPokeBall};
	PT_CHECK(!wild::choose(s, w, pokeBall) && s == before);

	wild::State ran = s;
	auto t = wild::choose(ran, w, {.kind = wild::Choice::Kind::Run});
	PT_CHECK(t && t->marsh && t->marsh->balls == 3 && !ran.battle && ran.last == wild::Outcome::Ran);

	wild::State fed = s;
	t = wild::choose(fed, w, {.kind = wild::Choice::Kind::Bait});
	PT_CHECK(t && t->marsh && (!fed.battle || fed.battle->marshCatch == battle::kMarshStart + 1));

	w.battle.species[2].catchRate = 255;
	std::uint16_t left = 3;
	while (s.battle) {
		t = wild::choose(s, w, {.kind = wild::Choice::Kind::Ball});
		PT_CHECK(t && t->marsh && t->marsh->balls == --left);
		if (!t || !t->marsh)
			break;
	}
	PT_CHECK(s.last == wild::Outcome::Caught || s.last == wild::Outcome::Ran);
	if (s.last == wild::Outcome::Caught)
		PT_CHECK(!s.caught.empty() && s.caught.back().ball == battle::kSafariBall);
}

void catching() {
	wild::World w = world();
	w.battle.species[2].catchRate = 255;
	w.itemPockets.assign(20, 0);
	for (std::uint16_t ball = battle::kMasterBall; ball <= battle::kPokeBall; ++ball)
		w.itemPockets[ball] = 2;
	w.itemPockets[17] = 1;
	wild::State s = walker(seedWhere(true));
	s.trainerId = 0xC8CE7175;
	s.bag[1] = {{17, 2}};
	s.bag[2] = {{battle::kPokeBall, 30}, {battle::kMasterBall, 1}};
	PT_CHECK(!wild::usable(s, w, battle::kPokeBall));  // no battle
	PT_CHECK(wild::arrive(s, w, 0, grass, 12));
	PT_CHECK(wild::usable(s, w, battle::kPokeBall) && wild::usable(s, w, battle::kMasterBall));
	PT_CHECK(!wild::usable(s, w, battle::kGreatBall));  // none in the bag
	PT_CHECK(!wild::usable(s, w, 17));                 // a Potion: not played in battle
	PT_CHECK(!wild::usable(s, w, 19));                 // no pocket
	const wild::State before = s;
	PT_CHECK(!wild::choose(s, w, {.kind = wild::Choice::Kind::Item, .item = battle::kGreatBall}) && s == before);

	wild::State poke = s;
	int thrown = 0;
	for (; thrown < 30 && poke.battle; ++thrown) {
		auto t = wild::choose(poke, w, {.kind = wild::Choice::Kind::Item, .item = battle::kPokeBall});
		PT_CHECK(t && t->thrown && t->thrown->ball == battle::kPokeBall);
		if (!t)
			break;
	}
	PT_CHECK(!poke.battle && poke.last == wild::Outcome::Caught && poke.bag[2][0].count == 30 - thrown);
	Lcg field = s.field;  // two draws a throw, one more each time the Pokémon broke free
	for (int i = 0; i < 2 * thrown + (thrown - 1); ++i)
		field.next();
	PT_CHECK(poke.field == field);

	wild::State master = s;
	const Battler foe = s.battle->battlers[1];
	auto t = wild::choose(master, w, {.kind = wild::Choice::Kind::Item, .item = battle::kMasterBall});
	PT_CHECK(t && t->thrown && t->thrown->caught && !master.battle && master.last == wild::Outcome::Caught);
	PT_CHECK(master.bag[2].size() == 1 && master.party.size() == 2 && master.participants == 0);
	PT_CHECK(master.caught.size() == 1 && master.caught[0].ball == battle::kMasterBall &&
	         master.caught[0].personality == foe.personality && master.caught[0].terrain == 2 &&
	         master.caught[0].level == foe.level && master.caught[0].place == s.battlePlace);
	const auto bit = [&](const wild::DexBits &bits) { return bits[(foe.species - 1u) / 8] >> ((foe.species - 1u) % 8) & 1; };
	PT_CHECK(bit(master.dexCaught) == 1 && bit(master.dexSeen) == 1 && bit(s.dexCaught) == 0 && bit(s.dexSeen) == 1);
	PT_CHECK(bit(before.dexSeen) == 1);  // seen as the battle began, caught or not
	const Battler &got = master.party[1];
	PT_CHECK(got.species == foe.species && got.hp == foe.hp && got.pp == foe.pp && got.trainerId == 0xC8CE7175);
	PT_CHECK(got.experience == w.battle.growth[0][foe.level] && got.level == foe.level);
	auto reloaded = wild::load(wild::save(master));
	PT_CHECK(reloaded && *reloaded == master);

	// A full party sends the catch to the first empty slot from the current box on (saves.md, Boxes).
	wild::State full = s;
	full.party.assign(6, member(200, 60));
	full.currentBox = 3;
	full.boxFilled[90] = full.boxFilled[91] = full.boxFilled[93] = true;
	PT_CHECK(wild::choose(full, w, {.kind = wild::Choice::Kind::Item, .item = battle::kMasterBall}));
	PT_CHECK(full.party.size() == 6 && full.currentBox == 3 && full.boxFilled[92] && full.boxed.size() == 1 &&
	         full.boxed[0].slot == 92 && full.boxed[0].pokemon == got);
	reloaded = wild::load(wild::save(full));
	PT_CHECK(reloaded && *reloaded == full);
	// From the last box, full, it wraps to the first, which becomes the current box.
	wild::State wraps = s;
	wraps.party.assign(6, member(200, 60));
	wraps.currentBox = 17;
	std::fill(wraps.boxFilled.begin() + 17 * 30, wraps.boxFilled.end(), true);
	PT_CHECK(wild::choose(wraps, w, {.kind = wild::Choice::Kind::Item, .item = battle::kMasterBall}));
	PT_CHECK(wraps.currentBox == 0 && wraps.boxed.size() == 1 && wraps.boxed[0].slot == 0);
	// No room anywhere: the ball is refused.
	wild::State noRoom = s;
	noRoom.party.assign(6, member(200, 60));
	noRoom.boxFilled.fill(true);
	const wild::State noRoomBefore = noRoom;
	PT_CHECK(!wild::usable(noRoom, w, battle::kMasterBall));
	PT_CHECK(!wild::choose(noRoom, w, {.kind = wild::Choice::Kind::Item, .item = battle::kMasterBall}) &&
	         noRoom == noRoomBefore);

	wild::State trainer = s;
	trainer.battle->kind = battle::Kind::Trainer;
	PT_CHECK(!wild::usable(trainer, w, battle::kPokeBall));
}

// Healing items (battle.md, Healing items): which items heal and how much, usable's member checks, the fighter healed
// in the battle and another member in the party, one item taken each time.
void healingItems() {
	wild::World w = world();
	w.itemPockets.assign(30, 1);
	w.items.resize(30);
	auto hp = [&](std::size_t item, std::uint8_t amount, std::uint8_t cures = 0) {
		w.items[item].partyParameters[0] = cures;
		w.items[item].partyParameters[5] = 0x04;
		w.items[item].partyParameters[13] = amount;
	};
	hp(17, 20);
	hp(24, 255);
	hp(23, 255, 0x3F);
	hp(28, 254);  // a Revive's half
	w.items[28].partyParameters[1] = 1;
	hp(29, 50);
	w.items[29].partyParameters[15] = 0xFB;  // a friendship change: not kept, so not played
	PT_CHECK(wild::healing(w, 17, 60) == 20 && wild::healing(w, 24, 60) == 60 && wild::healing(w, 23, 60) == 60);
	PT_CHECK(!wild::healing(w, 28, 60) && !wild::healing(w, 29, 60) && !wild::healing(w, 18, 60));

	wild::State s = walker(seedWhere(true));
	s.party.push_back(member(5, 30));
	s.party[1].hp = 4;
	s.bag[1] = {{17, 3}, {24, 1}, {18, 1}};
	PT_CHECK(wild::arrive(s, w, 0, grass, 12));
	PT_CHECK(!wild::usable(s, w, 17, 0));  // the fighter is at full HP
	PT_CHECK(wild::usable(s, w, 17, 1) && wild::usable(s, w, 17) && !wild::usable(s, w, 17, 2));
	PT_CHECK(!wild::usable(s, w, 18, 1));  // a status item: not played
	PT_CHECK(!wild::usable(s, w, 26, 1));  // none in the bag

	wild::State other = s;
	auto t = wild::choose(other, w, {.kind = wild::Choice::Kind::Item, .member = 1, .item = 17});
	PT_CHECK(t && t->healed == 20 && other.party[1].hp == 24 && other.bag[1][0].count == 2 && other.battle);
	PT_CHECK(t && t->actions.size() == 1 && t->actions[0].battler == 1);

	wild::State fighter = s;
	fighter.battle->battlers[0].hp = 10;
	t = wild::choose(fighter, w, {.kind = wild::Choice::Kind::Item, .member = 0, .item = 24});
	PT_CHECK(t && t->healed == 50 && fighter.bag[1].size() == 2);
	PT_CHECK(t && fighter.battle && fighter.battle->battlers[0].hp == 60 - (t->actions.empty() ? 0 : t->actions[0].damage));
	const wild::State before = s;
	PT_CHECK(!wild::choose(s, w, {.kind = wild::Choice::Kind::Item, .member = 0, .item = 17}) && s == before);
}

// With PT_ROM: which move effects the early game uses (battle.md, Move effects), ranked. A Pokémon counts once per
// effect among its moves: each grass slot of level 15 or less as a wild Pokémon of that level, its last four moves,
// and each Pokémon of a trainer whose Pokémon are all level 22 or less, as battle::trainerParty builds it.
void moveSurvey() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		return;
	}
	auto image = rom::Image::load(path);
	auto w = image ? wild::readWorld(*image) : rom::Result<wild::World>(std::unexpected(image.error()));
	PT_CHECK(w.has_value());
	if (!w) {
		return;
	}
	const battle::Data &d = w->battle;
	std::map<std::uint16_t, std::pair<int, std::uint16_t>> wildUse, trainerUse;  // effect: count, a move
	const auto count = [&](auto &use, const std::array<std::uint16_t, 4> &moves) {
		std::set<std::uint16_t> seen;
		for (const std::uint16_t m : moves) {
			if (m != 0 && m < d.moves.size() && seen.insert(d.moves[m].effect).second) {
				auto &[n, move] = use[d.moves[m].effect];
				++n;
				move = move == 0 ? m : move;
			}
		}
	};
	int wildCount = 0, trainerCount = 0;
	for (const auto &r : w->records) {
		for (const formats::GrassSlot &g : r ? r->grass : std::array<formats::GrassSlot, 12>{}) {
			if (r->grassRate == 0 || g.level > 15 || g.species == 0 || g.species >= d.learnsets.size()) {
				continue;
			}
			std::vector<std::uint16_t> known;
			for (const formats::LearnedMove &l : d.learnsets[g.species]) {
				if (l.level <= g.level && std::find(known.begin(), known.end(), l.move) == known.end()) {
					known.push_back(l.move);
				}
			}
			std::array<std::uint16_t, 4> last{};
			for (std::size_t i = 0; i < 4 && i < known.size(); ++i) {
				last[i] = known[known.size() - std::min<std::size_t>(known.size(), 4) + i];
			}
			count(wildUse, last);
			++wildCount;
		}
	}
	for (std::size_t t = 1; t < d.trainers.size(); ++t) {
		auto party = battle::trainerParty(static_cast<std::uint16_t>(t), d);
		if (!party || party->empty() ||
		    std::ranges::any_of(*party, [](const battle::Battler &b) { return b.level > 22; })) {
			continue;
		}
		for (const battle::Battler &b : *party) {
			count(trainerUse, b.moves);
			++trainerCount;
		}
	}
	std::vector<std::tuple<int, std::uint16_t, int, int, std::uint16_t>> ranked;  // total, effect, wild, trainers, move
	std::set<std::uint16_t> effects;
	for (const auto &[e, v] : wildUse) {
		effects.insert(e);
	}
	for (const auto &[e, v] : trainerUse) {
		effects.insert(e);
	}
	for (const std::uint16_t e : effects) {
		const int a = wildUse.contains(e) ? wildUse[e].first : 0, b = trainerUse.contains(e) ? trainerUse[e].first : 0;
		ranked.emplace_back(a + b, e, a, b, a ? wildUse[e].second : trainerUse[e].second);
	}
	std::ranges::sort(ranked, std::greater{});
	std::printf("wild_test: move effects of %d early wild and %d early trainers' Pokémon\n", wildCount, trainerCount);
	for (const auto &[total, e, a, b, m] : ranked) {
		std::printf("wild_test:   effect %3u: %4d (wild %4d, trainers %3d), e.g. move %u\n", e, total, a, b, m);
	}
	int damage = 0, stat = 0, confusing = 0, statusMoves = 0, fixed = 0, multi = 0, bides = 0, chants = 0;  // battle.md, Move coverage
	int marks = 0, foreseen = 0, imprisons = 0, rises = 0;
	int records = 0;
	for (std::size_t m = 1; m < d.moves.size(); ++m) {
		records += d.moves[m].pp > 0;
		damage += battle::damaging(d.moves[m]);
		stat += battle::statChange(d.moves[m]).has_value();
		confusing += d.moves[m].effect == battle::Effect::Confuse;
		statusMoves += d.moves[m].effect == battle::Effect::PutToSleep || d.moves[m].effect == battle::Effect::Paralyse ||
		               d.moves[m].effect == battle::Effect::Poison || d.moves[m].effect == battle::Effect::Toxic;
		fixed += d.moves[m].effect == battle::Effect::LevelDamage || d.moves[m].effect == battle::Effect::SonicBoom;
		multi += d.moves[m].effect == battle::Effect::MultiHit && d.moves[m].kind < 2;
		bides += d.moves[m].effect == battle::Effect::Bide;
		chants += d.moves[m].effect == battle::Effect::LuckyChant || d.moves[m].effect == battle::Effect::LockOn ||
		          d.moves[m].effect == battle::Effect::Teleport || d.moves[m].effect == battle::Effect::FocusEnergy ||
		          d.moves[m].effect == battle::Effect::MudSport || d.moves[m].effect == battle::Effect::AquaRing ||
		          d.moves[m].effect == battle::Effect::FollowMe;
		marks += d.moves[m].effect == battle::Effect::Foresight || d.moves[m].effect == battle::Effect::MeanLook ||
		         d.moves[m].effect == battle::Effect::Haze;
		foreseen += d.moves[m].effect == battle::Effect::FutureSight;
		imprisons += d.moves[m].effect == battle::Effect::Imprison;
		rises += d.moves[m].effect == battle::Effect::MagnetRise;
	}
	std::printf("wild_test: single battles play %d of %d move records: %d damaging, %d stat-stage, %d confusing, %d "
	            "putting to sleep, paralysing or poisoning, %d of fixed damage, %d multi-hit, %d Bide, %d Lucky Chant, Lock-On, "
	            "Teleport, Focus Energy, Mud Sport, Aqua Ring or Follow Me, %d Foresight, Mean Look or Haze, %d Future Sight, %d Imprison, %d Magnet Rise\n",
	            damage + stat + confusing + statusMoves + fixed + multi + bides + chants + marks + foreseen + imprisons + rises, records, damage,
	            stat, confusing, statusMoves, fixed, multi, bides, chants, marks, foreseen, imprisons, rises);
	PT_CHECK(wildCount > 0 && trainerCount > 0);
}

// With PT_ROM: the pockets of a few items whose bag tab is known from play (items.md, Bag pocket).
void itemPockets() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		return;
	}
	auto image = rom::Image::load(path);
	auto w = image ? wild::readWorld(*image) : rom::Result<wild::World>(std::unexpected(image.error()));
	PT_CHECK(w.has_value());
	if (!w) {
		std::fprintf(stderr, "wild_test: %s\n", w.error().message.c_str());
		return;
	}
	PT_CHECK(w->itemPockets.size() == 468 && w->items.size() == 468);
	PT_CHECK(w->items[17].price == 300 && w->items[4].price == 200);  // Potion, Poké Ball
	// Route 201: place 16, background 0; the terrain table as the harness read it (saves.md).
	PT_CHECK(w->zonePlaces.size() > 342 && w->zonePlaces[342] == 16 && w->zoneBackgrounds[342] == 0);
	PT_CHECK((std::array<std::uint8_t, 6>{w->backgroundTerrains[0], w->backgroundTerrains[1], w->backgroundTerrains[2],
	                                      w->backgroundTerrains[3], w->backgroundTerrains[4], w->backgroundTerrains[5]} ==
	          std::array<std::uint8_t, 6>{0, 7, 9, 2, 4, 6}));
	const std::pair<std::uint16_t, std::uint8_t> known[] = {{17, 1}, {4, 2}};  // Potion: Medicine, Poké Ball: Poké Balls
	for (const auto &[item, pocket] : known) {
		PT_CHECK(w->itemPockets.size() > item && w->itemPockets[item] == pocket);
	}
	// TM01, TM02, HM01 and HM08 (items 328, 329, 420, 427): items.md, TMs' moves.
	const auto &m = w->machineMoves;
	PT_CHECK(m[0] == 264 && m[1] == 337 && m[92] == 15 && m[99] == 431);
}

}  // namespace

// A catch's terrain (saves.md, A caught Pokémon's entry): the behaviours with their own, water, then the background's.
// The play time (saves.md): 5,983 frames are 100 s and 59,826 are 1,000 s, as in the harness; it stops at 999:59:59.
void playTime() {
	wild::PlayTime t;
	wild::advance(t, 5983);
	PT_CHECK(t.hours == 0 && t.minutes == 1 && t.seconds == 40);
	wild::advance(t, 59826);
	PT_CHECK(t.hours == 0 && t.minutes == 18 && t.seconds == 20);
	wild::PlayTime u;
	for (int i = 0; i < 5983; ++i)
		wild::advance(u, 1);
	PT_CHECK(u.seconds == 40 && u.minutes == 1);
	wild::PlayTime last{999, 59, 58, 0};
	wild::advance(last, 300);
	PT_CHECK(last.hours == 999 && last.minutes == 59 && last.seconds == 59);
	wild::State s;
	s.playTime = {12, 34, 56, 1234};
	auto back = wild::load(wild::save(s));
	PT_CHECK(back && back->playTime == s.playTime);
	s.playTime.cycles = wild::cyclesPerSecond;
	PT_CHECK(!wild::load(wild::save(s)));
}

void terrains() {
	wild::World w;
	w.tiles[0x50] = wild::waterBit;
	for (std::size_t i = 0; i < w.backgroundTerrains.size(); ++i)
		w.backgroundTerrains[i] = static_cast<std::uint8_t>(i + 100);
	PT_CHECK(wild::terrainOf(w, 0x02, 4) == 2 && wild::terrainOf(w, 0x03, 4) == 2 && wild::terrainOf(w, 0x20, 4) == 8);
	PT_CHECK(wild::terrainOf(w, 0x21, 4) == 1 && wild::terrainOf(w, 0xA8, 4) == 6 && wild::terrainOf(w, 0xA6, 4) == 0x0A);
	PT_CHECK(wild::terrainOf(w, 0x08, 4) == 5 && wild::terrainOf(w, 0x50, 4) == 7);
	PT_CHECK(wild::terrainOf(w, 0x00, 4) == 104 && wild::terrainOf(w, 0x05, 22) == 122 && !wild::terrainOf(w, 0x05, 23));
}

// A trainer of battle kind 2 with two Pokémon: a double battle (battle-doubles.md, Double battles), played to
// its end.
void doubles() {
	wild::World w = world();
	w.battle.trainers.resize(6);
	w.battle.parties.resize(6);
	w.battle.classGenders = {0, 0, 1};
	w.battle.prizeRates = {0, 0, 25};
	formats::trainer::Member m;
	m.level = 3;
	m.species = 2;
	w.battle.trainers[4].trainerClass = 2;
	w.battle.trainers[4].aiFlags = 1;
	w.battle.trainers[4].battleKind = 2;
	w.battle.parties[4] = {m, m};
	w.battle.trainers[5] = w.battle.trainers[4];
	w.battle.parties[5] = {m, m, m};
	wild::State s = walker(1);
	s.party.push_back(member(200, 60));
	s.party.push_back(member(200, 60));
	s.party[0].hp = 0;  // the first two able to fight go out: members 1 and 2
	s.battleSeed = 0x2468ACE0;
	s.money = 100;
	const wild::State before = s;
	PT_CHECK(!wild::beginTrainer(s, w, {.enemy1 = 5}) && s == before);  // three Pokémon: replacements not played
	PT_CHECK(wild::beginTrainer(s, w, {.enemy1 = 4}) && s.doubles && !s.battle && s.trainer == 4);
	if (!s.doubles)
		return;
	PT_CHECK((s.doublesMembers == std::array<std::uint8_t, 2>{1, 2}) && s.doubles->rng.state == 0x2468ACE0);
	PT_CHECK(s.doubles->criticals && s.doubles->aiFlags == 1 && s.doubles->battlers[1].species == 2);
	PT_CHECK(!wild::beginTrainer(s, w, {.enemy1 = 4}));
	PT_CHECK(!wild::choose(s, w, {}));  // not the single battle's menu
	auto saved = wild::load(wild::save(s));
	PT_CHECK(saved && *saved == s);
	const std::uint32_t experience = s.party[1].experience;
	for (int i = 0; i < 20 && s.doubles; ++i) {
		auto t = wild::chooseDouble(s, w, {battle::Choice{0, 1}, battle::Choice{0, 3}});
		PT_CHECK(t.has_value());
		if (!t)
			return;
	}
	PT_CHECK(!s.doubles && s.last == wild::Outcome::Won && s.trainer == 0 && s.money > 100);
	PT_CHECK(s.party[1].experience > experience && s.party[2].experience > experience && s.party[0].experience == 0);
	PT_CHECK(!wild::chooseDouble(s, w, {}));

	wild::State three = walker(1);  // member 1 falls and member 2 comes in for it
	three.party.push_back(member(2, 60));
	three.party.push_back(member(2, 60));
	three.party[0].attack = 2;
	three.party[0].hp = 1;
	three.battleSeed = 0x13579BDF;
	PT_CHECK(wild::beginTrainer(three, w, {.enemy1 = 4}) && three.doubles && three.doubles->playerReserves == 1);
	auto aim = [&] {  // at a standing foe
		const std::uint8_t foe = three.doubles->battlers[1].hp > 0 ? 1 : 3;
		return std::array<battle::Choice, 2>{battle::Choice{0, foe}, battle::Choice{0, foe}};
	};
	for (int i = 0; i < 20 && three.doubles && three.doubles->replacing == 4; ++i)
		PT_CHECK(wild::chooseDouble(three, w, aim()));
	PT_CHECK(three.doubles && three.doubles->replacing == 0);
	if (!three.doubles || three.doubles->replacing != 0)
		return;
	const wild::State waiting = three;
	PT_CHECK(!wild::chooseDouble(three, w, {}) && three == waiting);
	PT_CHECK(!wild::replaceDouble(three, w, 0) && !wild::replaceDouble(three, w, 1) && !wild::replaceDouble(three, w, 9));
	PT_CHECK(wild::replaceDouble(three, w, 2) && three.party[0].hp == 0 && three.doublesMembers[0] == 2);
	PT_CHECK(three.doubles->battlers[0].hp == three.party[2].hp && three.doubles->playerReserves == 0);
	PT_CHECK(!wild::replaceDouble(three, w, 2));
	for (int i = 0; i < 30 && three.doubles; ++i)
		PT_CHECK(wild::chooseDouble(three, w, aim()));
	PT_CHECK(!three.doubles && three.last.has_value());

	wild::State one = walker(1);  // one able to fight: refused
	one.party.push_back(member(200, 60));
	one.party[1].hp = 0;
	PT_CHECK(!wild::beginTrainer(one, w, {.enemy1 = 4}) && !one.doubles);
}

// Command 672's multi battle: the player's one out and a partner against two trainers of one Pokémon each (battle.md,
// Multi battles), played to its end.
void multis() {
	wild::World w = world();
	w.battle.trainers.resize(7);
	w.battle.parties.resize(7);
	w.battle.classGenders = {0, 0, 1};
	w.battle.prizeRates = {0, 0, 25};
	formats::trainer::Member m;
	m.level = 3;
	m.species = 2;
	for (std::size_t t = 4; t <= 6; ++t) {
		w.battle.trainers[t].trainerClass = 2;
		w.battle.trainers[t].aiFlags = static_cast<std::uint32_t>(t);
		w.battle.parties[t] = {m};
	}
	w.battle.parties[3] = {m, m};
	wild::State s = walker(1);
	s.party.push_back(member(200, 60));
	s.battleSeed = 0x2468ACE0;
	s.money = 100;
	const wild::State before = s;
	PT_CHECK(!wild::beginTrainer(s, w, {.enemy1 = 4, .partner = 3, .enemy2 = 6}) && s == before);  // two Pokémon
	PT_CHECK(wild::beginTrainer(s, w, {.enemy1 = 4, .partner = 5, .enemy2 = 6}) && s.doubles && s.trainer == 4 &&
	         s.secondTrainer == 6 && s.partner == 5);
	if (!s.doubles)
		return;
	PT_CHECK(s.doubles->multi && s.doubles->aiFlags == 4 && s.doubles->partnerFlags == 5 && s.doubles->secondFlags == 6);
	PT_CHECK(s.doubles->battlers[2].species == 2 && s.doubles->battlers[2].trainerId == 0 && s.doubles->playerReserves == 1);
	s.traded.push_back({.personality = 0x1234u, .trainerName = {0x12B, 0xFFFF}, .trainerGender = 1, .language = 2,
	                    .level = 9, .contest = {1, 2, 3, 4, 5}});
	auto saved = wild::load(wild::save(s));
	PT_CHECK(saved && *saved == s && saved->traded.size() == 1);
	const std::uint32_t experience = s.party[0].experience;
	for (int i = 0; i < 20 && s.doubles; ++i) {
		const std::uint8_t foe = s.doubles->battlers[1].hp > 0 ? 1 : 3;
		auto t = wild::chooseDouble(s, w, {battle::Choice{0, foe}, battle::Choice{3, 9}});  // the second is not read
		PT_CHECK(t.has_value() && t->partner.has_value());
		if (!t)
			return;
	}
	PT_CHECK(!s.doubles && s.last == wild::Outcome::Won && s.trainer == 0 && s.secondTrainer == 0 && s.partner == 0);
	PT_CHECK(s.party[0].experience > experience && s.party[1].experience == before.party[1].experience);
	auto one = battle::prize(4, w.battle);
	PT_CHECK(one && s.money == 100 + 2 * *one);
}

// Command 701's wild battle (battle.md, A scripted wild battle): the wild Pokémon's draws from the field generator,
// the battle against the first member able to fight, and the step counter kept.
void scripted() {
	wild::World w = world();
	w.zonePlaces = {7, 9};
	wild::State s = walker(1);
	s.party.push_back(member(200, 60));
	s.party[0].hp = 0;
	s.field.state = 0x12345678u;
	s.steps = 3;
	s.battleSeed = 0x3A0C5E8Eu;
	const wild::State before = s;
	PT_CHECK(!wild::beginScripted(s, w, 1, 0, 0, 15) && s == before);  // no species 0
	s.party[0].ability = 28;  // Synchronize at slot 0, fainted: its draws are not played
	PT_CHECK(!wild::beginScripted(s, w, 1, 0, 2, 15));
	s.party[0].ability = before.party[0].ability;
	PT_CHECK(wild::beginScripted(s, w, 1, 0, 2, 15) && s.battle && s.fighting == 1 && s.steps == 3);
	if (!s.battle)
		return;
	// The draws as the harness saw for seed 0x12345678: personality 0x768710E8, IVs 0x1211185A, 16 in all.
	Lcg field{0x12345678u};
	auto want = battle::wildPokemon(field, 2, 15, w.battle);
	PT_CHECK(want && s.battle->battlers[1] == *want && s.field.state == field.state);
	PT_CHECK(s.battle->battlers[1].personality == 0x768710E8u && s.battle->battlers[1].ivs == 0x1211185Au);
	PT_CHECK(s.battle->kind == battle::Kind::Wild && s.battle->criticals && s.battlePlace == 9 && !s.battleSeed);
	PT_CHECK(!wild::beginScripted(s, w, 1, 0, 2, 15));  // a battle already on
}

void gifts() {
	wild::World w = world();
	w.zonePlaces = {7, 9};
	wild::State s;
	s.field.state = 0x12345678u;
	s.trainerId = 0xC8CE7175u;
	s.party = {member(50, 30)};
	w.battle.species[2].friendship = 70;  // the species' base, which a gift starts with
	auto got = wild::receive(s, w, 1, 2, 5, 0);
	PT_CHECK(got && *got && s.party.size() == 2);
	if (s.party.size() == 2) {
		const Battler &b = s.party[1];
		PT_CHECK(b.species == 2 && b.level == 5 && b.personality == 0x84EA0B71u && b.ivs == 0x3A70598Au);
		PT_CHECK(b.trainerId == 0xC8CE7175u && b.experience == 5000 && b.hp == b.maxHp && b.moves[0] == 33);
		PT_CHECK(b.friendship == 70);
	}
	PT_CHECK(s.caught.size() == 1 && s.caught[0] == (wild::Catch{0x84EA0B71u, 4, 9, 24, 5}));
	PT_CHECK((s.dexCaught[0] & 2) != 0 && (s.dexSeen[0] & 2) != 0);

	// Six in the party: the four draws, nothing added.
	wild::State full = s;
	full.party.resize(6, member(50, 30));
	full.dexCaught = full.dexSeen = {};
	Lcg after = full.field;
	for (int i = 0; i < 4; ++i)
		after.next();
	got = wild::receive(full, w, 1, 2, 5, 0);
	PT_CHECK(got && !*got && full.party.size() == 6 && full.field == after && full.caught.size() == 1);
	PT_CHECK(full.dexCaught[0] == 0 && full.dexSeen[0] == 0);

	// Refused, with nothing drawn: a zone past the World's, no species.
	const Lcg before = s.field;
	PT_CHECK(!wild::receive(s, w, 2, 2, 5, 0) && !wild::receive(s, w, 1, 9, 5, 0));
	PT_CHECK(s.field == before && s.party.size() == 2);
	// A held item goes with it (tools/harness/save_gift.py, held).
	got = wild::receive(s, w, 1, 2, 5, 17);
	PT_CHECK(got && *got && s.party.size() == 3 && s.party.back().item == 17);
}

// Command 151's egg (script-commands/100-199.md, Command 151; tools/harness/script_egg.py): the four draws as
// for 150, at level 1, an egg with its species' cycles as friendship, no Pokédex bit; nothing with six in the
// party. An egg never fights: the battle sends in the first member that is not one.
void eggs() {
	wild::World w = world();
	wild::State s;
	s.field.state = 0x12345678u;
	s.trainerId = 0xC8CE7175u;
	s.party = {member(50, 30)};
	w.battle.species[2].eggCycles = 10;
	auto got = wild::receiveEgg(s, w, 2, 2011);
	PT_CHECK(got && *got && s.party.size() == 2);
	if (s.party.size() == 2) {
		const Battler &b = s.party[1];
		PT_CHECK(b.egg && b.species == 2 && b.level == 1 && b.personality == 0x84EA0B71u && b.ivs == 0x3A70598Au);
		PT_CHECK(b.trainerId == 0xC8CE7175u && b.friendship == 10 && b.hp == b.maxHp);
		PT_CHECK(!battle::able(b) && battle::able(s.party[0]));
	}
	PT_CHECK(s.caught.size() == 1 && s.caught[0] == (wild::Catch{0x84EA0B71u, 4, 0, 0, 0, 2011}));
	PT_CHECK(s.dexCaught == wild::DexBits{} && s.dexSeen == wild::DexBits{});
	PT_CHECK(wild::load(wild::save(s)) == s);

	wild::State full = s;
	full.party.resize(6, member(50, 30));
	const wild::State before = full;
	got = wild::receiveEgg(full, w, 2, 2011);
	PT_CHECK(got && !*got && full == before);
	PT_CHECK(!wild::receiveEgg(s, w, 9, 2011) && s.party.size() == 2);

	// The egg first, a member able to fight second: the battle sends in the second.
	wild::State lead = walker(1);
	lead.party = {s.party[1], member(200, 60)};
	lead.field.state = 0x12345678u;
	PT_CHECK(wild::beginScripted(lead, w, 1, 0, 2, 15) && lead.fighting == 1);
	wild::State eggOnly = walker(1);
	eggOnly.party = {s.party[1]};
	PT_CHECK(!wild::beginScripted(eggOnly, w, 1, 0, 2, 15));
}

int main() {
	terrains();
	playTime();
	tiles();
	meeting();
	repel();
	sweetScent();
	turnsAndReturn();
	trainers();
	roared();
	respawns();
	saveAndLoad();
	catching();
	marsh();
	healingItems();
	itemPockets();
	moveSurvey();
	doubles();
	multis();
	scripted();
	gifts();
	eggs();
	return test::finish("wild_test");
}
