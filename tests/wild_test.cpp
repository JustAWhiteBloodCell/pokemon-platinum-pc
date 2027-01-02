// Wild encounters on the field up to the battle's end (src/sim/wild.h) on a synthetic world built here:
// which tiles draw, the battle a passing step starts and the seed it starts from, the turns, the return of
// HP and PP to the party, and refusals. The recorded walks in the game's grass (PT_WILD_WALK) replay in
// play_test. Roar, respawns, save and load, the Great Marsh, catching, healing and the bag are in
// wild_items_test.cpp; play time, terrains, double, multi and scripted battles, gifts and eggs in
// wild_kinds_test.cpp; one executable.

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
#include "wild_test.h"
#include "sim/battle/play_on.h"
#include "sim/wild.h"
#include "sim/wild_internal.h"

using namespace pt;
using namespace pt::sim;
using battle::Battler;

formats::move::Move mv(std::uint8_t power) {
	formats::move::Move m;
	m.kind = 0;
	m.power = power;
	m.accuracy = 100;
	m.pp = 30;
	return m;
}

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
	// One with battlers of another version is refused, its checksum right.
	{
		constexpr std::size_t kBattlersVersion = 8;  // after the magic and the version
		auto older = wild::save(walker(1));
		older.resize(older.size() - 4);
		--older[kBattlersVersion];
		std::uint32_t sum = 2166136261u;  // FNV-1a
		for (std::uint8_t b : older) {
			sum = (sum ^ b) * 16777619u;
		}
		for (int i = 0; i < 4; ++i) {
			older.push_back(static_cast<std::uint8_t>(sum >> (8 * i)));
		}
		auto read = wild::load(older);
		PT_CHECK(!read && read.error().message.contains("version"));
	}
	wild::State kept = walker(seedWhere(true));
	kept.repel = 1;
	PT_CHECK(wild::load(wild::save(kept)) == kept);
	const wild::State before = kept;
	auto r = wild::arrive(kept, w, 0, grass, {12});  // the wild level 3, the lead's 20
	Lcg three{seedWhere(true)};
	for (int i = 0; i < 3; ++i)
		three.next();
	PT_CHECK(r && !*r && !kept.battle && kept.field == three && kept.repel == before.repel);
	wild::State low = before;
	low.party[0].level = 3;
	r = wild::arrive(low, w, 0, grass, {12});
	PT_CHECK(r && *r && low.battle);
	wild::State fainted = before;
	fainted.party.insert(fainted.party.begin(), fainted.party[0]);
	fainted.party[0].level = 3;
	fainted.party[0].hp = 0;
	r = wild::arrive(fainted, w, 0, grass, {12});
	PT_CHECK(r && !*r && !fainted.battle);
}

void tiles() {
	const wild::World w = world();
	wild::State s = walker(seedWhere(true));
	const wild::State before = s;
	auto r = wild::arrive(s, w, 0, plain, {12});
	PT_CHECK(r && !*r && s == before);
	r = wild::arrive(s, w, 0, water, {12});  // the record's surf table is empty: rate 0 (encounters.md, On water)
	PT_CHECK(r && !*r && s == before);
	r = wild::arrive(s, w, 1, grass, {12});  // a zone without wild Pokémon
	PT_CHECK(r && !*r && s == before);
	r = wild::arrive(s, w, 1, water, {12});  // its water too, as the Distortion World's void: no draw, no refusal
	PT_CHECK(r && !*r && s == before);
	PT_CHECK(!wild::arrive(s, w, 2, grass, {12}) && s == before);  // past the zone table
	wild::State nobody = before;
	nobody.party[0].hp = 0;
	r = wild::arrive(nobody, w, 0, grass, {12});
	PT_CHECK(r && !*r && nobody.field == before.field);
	PT_CHECK(!wild::arrive(s, w, 0, grass, {24}) && s == before);  // no such hour
}

void meeting() {
	const wild::World w = world();
	wild::State s = walker(seedWhere(false));
	auto r = wild::arrive(s, w, 0, grass, {12});
	Lcg one{seedWhere(false)};
	one.next();  // the first rate check fails, and the second is not drawn
	PT_CHECK(r && !*r && !s.battle && s.field == one);

	s = walker(seedWhere(true));
	r = wild::arrive(s, w, 0, grass, {12});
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
	PT_CHECK(!wild::arrive(s, w, 0, grass, {12}));  // no field step during a battle

	wild::State pinned = walker(seedWhere(true));
	pinned.battleSeed = 0x310CFF19;
	PT_CHECK(wild::arrive(pinned, w, 0, grass, {12}) && pinned.battle && !pinned.battleSeed);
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
	auto r = wild::scent(s, w, 0, grass, {12});
	PT_CHECK(r && *r && s.battle && s.steps == 0);
	if (!s.battle)
		return;
	Lcg field{seedWhere(false)};
	field.next();  // the slot
	auto enemy = battle::wildPokemon(field, 2, 3, w.battle);
	PT_CHECK(enemy && s.battle->battlers[1] == *enemy && s.field == field);
	PT_CHECK(!wild::scent(s, w, 0, grass, {12}));  // not during a battle

	const wild::State before = walker(seedWhere(false));
	wild::State t = before;
	for (const auto &[zone, tile] : {std::pair<std::uint16_t, std::uint8_t>{0, plain}, {1, grass}}) {
		r = wild::scent(t, w, zone, tile, {12});
		PT_CHECK(r && !*r && t == before);
	}
	r = wild::scent(t, w, 0, water, {12});  // an empty surf table: nothing
	PT_CHECK(r && !*r && !wild::scent(t, w, 0, grass, {24}) && t == before);
	wild::World none = w;
	none.records[0]->grassRate = 0;
	r = wild::scent(t, none, 0, grass, {12});
	PT_CHECK(r && !*r && t == before);
	t.party[0].hp = 0;
	r = wild::scent(t, w, 0, grass, {12});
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
	PT_CHECK(wild::arrive(s, w, 0, grass, {12}));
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
	weak.party[0].friendship = 150;
	weak.money = 3500;
	weak.badges = 0x03;
	PT_CHECK(wild::arrive(weak, w, 0, grass, {12}));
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
	PT_CHECK(lost.party[0].friendship == 149);  // a faint costs one (battle.md, Friendship)
	PT_CHECK(paid == 6u * 4 * 20 && lost.money == 3500 - paid);  // two badges' rate, level 20
	weak.money = 100;
	fight(weak, w);
	PT_CHECK(!weak.battle && weak.last == wild::Outcome::Lost && weak.money == 0);  // no more than the player has

	// With another able to fight, the battle waits for a switch: a move, a switch to the fainted one or to nobody is
	// refused; the newcomer then wins, and the experience goes to it alone, the fainted one having none.
	wild::State two = walker(seedWhere(true));
	two.party = {member(1, 1), member(200, 60)};
	PT_CHECK(wild::arrive(two, w, 0, grass, {12}));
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
	PT_CHECK(wild::arrive(pair, w, 0, grass, {12}));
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

	// A member on the bench that holds an Exp. Share gets half of it, and a fallen one nothing (battle.md, Experience
	// shared).
	wild::World sharing = w;
	sharing.battle.holds.assign(2, {});
	sharing.battle.holds[1] = {static_cast<std::uint8_t>(battle::HoldEffect::ExpShare), 0};
	wild::State bench = walker(seedWhere(true));
	bench.party = {member(200, 60), member(200, 60), member(200, 60)};
	bench.party[1].item = bench.party[2].item = 1;
	bench.party[2].hp = 0;
	PT_CHECK(wild::arrive(bench, sharing, 0, grass, {12}));
	const std::uint32_t shared = 50u * bench.battle->battlers[1].level / 7 / 2;
	wild::State seated = bench;  // and the fallen one's moves are kept for Assist
	seated.battle->battlers[1].hp = seated.battle->battlers[1].maxHp = 999;
	PT_CHECK(wild::choose(seated, sharing, {.slot = 0}) && seated.battle && seated.battle->fallen[0][2] == bench.party[2].moves);
	fight(bench, sharing);
	PT_CHECK(bench.last == wild::Outcome::Won && bench.party[0].experience == shared);
	PT_CHECK(bench.party[1].experience == shared && bench.party[2].experience == 0);

	// A won battle finds items, a lost one none (battle.md, Items found after a battle).
	wild::World finding = w;
	finding.battle.finds.honey.fill(100);
	for (const bool won : {true, false}) {
		wild::State finder = walker(seedWhere(true));
		finder.party = {won ? member(200, 60) : member(1, 1)};
		finder.party[0].ability = static_cast<std::uint8_t>(battle::Ability::HoneyGather);
		PT_CHECK(wild::arrive(finder, finding, 0, grass, {.hour = 12}));
		fight(finder, finding);
		PT_CHECK(finder.last == (won ? wild::Outcome::Won : wild::Outcome::Lost));
		PT_CHECK(finder.party[0].item == (won ? battle::kHoney : 0));
	}

	// Perish Song's counts at 0 for both: both faint at the turn's end and the battle is won, with no wait for the
	// member left and no experience for the fallen fighter (battle-moves.md, Perish Song).
	wild::State doomed = walker(seedWhere(true));
	doomed.party = {member(1, 200), member(200, 60)};
	PT_CHECK(wild::arrive(doomed, w, 0, grass, {12}));
	for (Battler &b : doomed.battle->battlers) {
		b.moveEffects |= battle::kPerishing;
	}
	doomed.battle->perish = {};
	const wild::State unsung = doomed;
	PT_CHECK(wild::choose(doomed, w, {}));
	PT_CHECK(!doomed.battle && doomed.last == wild::Outcome::Won && doomed.party[0].hp == 0);
	PT_CHECK(doomed.party[0].experience == unsung.party[0].experience && doomed.party[1] == unsung.party[1]);

	// Sand takes both at the turn's end with nobody left: the battle is lost (battle.md, A faint at the turn's end).
	wild::State buried = walker(seedWhere(true));
	buried.party = {member(1, 200)};
	PT_CHECK(wild::arrive(buried, w, 0, grass, {12}));
	for (Battler &b : buried.battle->battlers) {
		b.hp = 60;  // a sixteenth of the maximum, and the blows of 1 Attack take less
		b.maxHp = 960;
		b.attack = b.spAttack = 1;
	}
	buried.battle->weather = battle::Weather::Sand;
	buried.battle->weatherLeft = 5;
	PT_CHECK(wild::choose(buried, w, {}) && !buried.battle && buried.last == wild::Outcome::Lost);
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
	PT_CHECK(!wild::beginTrainer(s, w, {.enemy1 = 3}) && !wild::beginTrainer(s, w, {.enemy1 = 0}) && s == before);
	PT_CHECK(!wild::beginTrainer(s, w, {.enemy1 = 9}) && s == before);
	// A partner without a second enemy: the same single battle (battle-doubles.md, Multi battles).
	wild::State partnered = s;
	PT_CHECK(wild::beginTrainer(partnered, w, {.enemy1 = 1, .partner = 2}) && partnered.battle && !partnered.doubles &&
	         partnered.partner == 0);
	PT_CHECK(wild::beginTrainer(s, w, {.enemy1 = 1}) && s.battle && s.trainer == 1 && partnered == s);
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
	// The first falls to its poison at the turn's end, before the slower fighter's own takes that one: the experience
	// and the level come first (battle.md, The order at the turn's end), and with nobody left the battle is lost.
	constexpr std::uint16_t kSplash = 11;
	w.battle.moves.resize(std::max<std::size_t>(w.battle.moves.size(), kSplash + 1));
	w.battle.moves[kSplash] = {.effect = std::to_underlying(battle::Effect::Splash), .kind = 2, .pp = 40,
	                           .target = std::to_underlying(battle::Target::User)};
	for (const std::uint32_t own : {battle::kPoisoned, 0xF80u}) {  // an eighth, and the fifteenth turn of bad poison
		wild::State late = walker(1);
		late.party[0].experience = w.battle.growth[0][21] - 1;
		PT_CHECK(wild::beginTrainer(late, w, {.enemy1 = 2}));
		battle::Battler &fighter = late.battle->battlers[0], &foe = late.battle->battlers[1];
		fighter.moves = {kSplash, 0, 0, 0};
		fighter.pp = {40, 0, 0, 0};
		fighter.status = own;
		fighter.speed = 1;
		foe.status = battle::kPoisoned;
		foe.hp = 1;
		foe.attack = 1;
		const auto turn = wild::choose(late, w, {});
		PT_CHECK(turn && turn->gains.size() == 1 && late.party[0].level == 21);
		if (!turn) {
			std::fprintf(stderr, "%s\n", turn.error().message.c_str());
			continue;
		}
		using Kind = battle::Turn::EndStep::Kind;
		PT_CHECK(turn->ends.size() == 3 && turn->ends[0].battler == 1 && turn->ends[1].kind == Kind::Gains &&
		         turn->ends[2].battler == 0 && turn->ends[2].hp == late.party[0].hp);
		PT_CHECK(turn->ends[1].maxHp == late.party[0].maxHp && turn->ends[2].hp < turn->ends[1].hp);
		if (own == battle::kPoisoned) {
			PT_CHECK(late.battle && late.enemyMember == 1 && late.battle->battlers[0].hp == turn->ends[2].hp);
		} else if (late.party[0].hp == 0) {
			PT_CHECK(!late.battle && late.last == wild::Outcome::Lost);
		}
	}
}

// With playing on, a turn refused after a trainer's Pokémon fell at its end is played again from before the end: here a
// hold on the slower fighter with Magic Guard. The experience is given once when it falls again, and not at all when what
// felled it is dropped, as Leech Seed is.
void fallPlayedAgain() {
	constexpr std::uint16_t kSplash = 11;
	wild::World w = world();
	w.battle.moves[kSplash] = {.effect = std::to_underlying(battle::Effect::Splash), .kind = 2, .pp = 40,
	                           .target = std::to_underlying(battle::Target::User)};
	w.battle.trainers.resize(2);
	w.battle.parties.resize(2);
	w.battle.classGenders = {0, 0, 1};
	w.battle.prizeRates = {0, 0, 25};
	w.battle.trainers[1].trainerClass = 2;
	formats::trainer::Member m;
	m.level = 3;
	m.species = 2;
	w.battle.parties[1] = {m, m};
	int refused = 0;
	battle::playOnIn(w.battle, [&](const std::string &rule) {
		refused += rule.contains("hold on a battler with Magic Guard") ? 1 : 0;
	});
	for (const bool seeded : {false, true}) {
		wild::State s = walker(1);
		PT_CHECK(wild::beginTrainer(s, w, {.enemy1 = 1}));
		if (!s.battle) {
			return;
		}
		battle::Battler &fighter = s.battle->battlers[0], &foe = s.battle->battlers[1];
		fighter.moves = foe.moves = {kSplash, 0, 0, 0};
		fighter.pp = foe.pp = {40, 0, 0, 0};
		fighter.speed = 1;
		fighter.ability = battle::raw(battle::Ability::MagicGuard);
		fighter.condition = 3 * battle::kTrapTurn;
		foe.hp = 1;  // no battler is kept as the holder, as the hold would end with the foe that falls
		foe.status = seeded ? 0u : battle::kPoisoned;
		foe.moveEffects = seeded ? battle::kSeeded : 0u;  // by battler 0
		const std::uint32_t before = s.party[0].experience;
		refused = 0;
		const auto turn = wild::choose(s, w, {});
		PT_CHECK(turn && refused == 1);
		if (!turn) {
			std::fprintf(stderr, "%s\n", turn.error().message.c_str());
			continue;
		}
		PT_CHECK(turn->gains.size() == (seeded ? 0u : 1u) && s.battle && s.enemyMember == (seeded ? 0 : 1));
		PT_CHECK(s.party[0].experience == before + (seeded ? 0u : turn->gains.at(0).gain.experience));
		PT_CHECK(seeded || turn->gains.at(0).gain.experience > 0);
	}
}

// Members that fall to Stealth Rock as they come in (battle-moves-3.md, Onto what lies on a side).
void fallsToTheRocks() {
	wild::World w = world();
	w.battle.trainers.resize(2);
	w.battle.parties.resize(2);
	w.battle.classGenders = {0, 0, 1};
	w.battle.prizeRates = {0, 0, 25};
	w.battle.trainers[1].trainerClass = 2;
	formats::trainer::Member m;
	m.level = 3;
	m.species = 2;
	w.battle.parties[1] = {m, m, m};
	const auto begun = [&] {
		wild::State s = walker(1);
		s.party.push_back(s.party[0]);
		PT_CHECK(wild::beginTrainer(s, w, {.enemy1 = 1}) && s.battle && s.battle->reserves == 2);
		s.battle->rocks = {true, true};
		s.battle->battlers[0].speed = 200;
		return s;
	};
	// The trainer's second, sent in after a faint, falls and gives its experience, and its third comes in; or none is left.
	for (const bool last : {false, true}) {
		wild::State s = begun();
		s.battle->battlers[1].hp = 1;
		s.battle->reserve[0].hp = 1;
		s.battle->reserve[1].hp = last ? 1 : s.battle->reserve[1].hp;
		for (int i = 0; i < 20 && s.battle && s.battle->reserves == 2; ++i) {
			const auto turn = wild::choose(s, w, {});
			PT_CHECK(turn.has_value());
			if (!turn || turn->gains.empty()) {
				continue;
			}
			PT_CHECK(turn->fallen.size() == (last ? 2u : 1u) && turn->gains.size() == turn->fallen.size() + 1);
			PT_CHECK(turn->fallen.at(0).as.hp == 1 && turn->fallen.at(0).gains == 1);
			PT_CHECK(last ? !s.battle && s.last == wild::Outcome::Won : s.battle && s.battle->battlers[1].hp > 0 && !s.battle->over);
		}
		PT_CHECK(!s.battle || s.battle->reserves == 0);
	}
	// The player's falls on a switch: the foe's move finds nobody, and another must be sent in.
	wild::State s = begun();
	s.party[1].hp = 1;
	const auto pp = s.battle->battlers[1].pp;
	const auto turn = wild::choose(s, w, {.kind = wild::Choice::Kind::Switch, .member = 1});
	PT_CHECK(turn && wild::waiting(s) && s.fighting == 1 && s.party[1].hp == 0 && s.battle->battlers[1].pp != pp);
	PT_CHECK(turn && turn->actions.size() == 1 && !turn->actions[0].hit);
	PT_CHECK(wild::choose(s, w, {.kind = wild::Choice::Kind::Switch, .member = 0}) && !wild::waiting(s) && s.fighting == 0);
}

// U-turn that knocks a trainer's Pokémon out with more to come: the member that comes in has no part in its experience
// (battle-moves.md, U-turn), and the turn's end comes for that member (battle.md, Fainting).
void leavesAsItKnocksOut() {
	constexpr std::uint16_t kUTurn = 369;
	wild::World w = world();
	w.battle.moves.resize(std::max<std::size_t>(w.battle.moves.size(), kUTurn + 1));
	w.battle.moves[kUTurn] = {.effect = std::to_underlying(battle::Effect::UTurn), .power = 200, .accuracy = 100, .pp = 20};
	w.battle.trainers.resize(2);
	w.battle.parties.resize(2);
	w.battle.classGenders = {0, 0, 1};
	w.battle.prizeRates = {0, 0, 25};
	w.battle.trainers[1].trainerClass = 2;
	formats::trainer::Member m;
	m.level = 3;
	m.species = 2;
	w.battle.parties[1] = {m, m};
	wild::State s = walker(1);
	s.party.push_back(member(5, 5));
	PT_CHECK(wild::beginTrainer(s, w, {.enemy1 = 1}));
	if (!s.battle) {
		return;
	}
	battle::Battler &fighter = s.battle->battlers[0];
	fighter.moves = {kUTurn, 0, 0, 0};
	fighter.pp = {20, 0, 0, 0};
	fighter.speed = 200;
	s.battle->battlers[1].hp = 1;
	s.battle->weather = battle::Weather::Sand;
	s.battle->weatherLeft = 5;
	const std::array<std::uint32_t, 2> before{s.party[0].experience, s.party[1].experience};
	const std::uint16_t whole = s.party[1].hp;
	const auto turn = wild::choose(s, w, {.passTo = 1});
	PT_CHECK(turn && turn->playerForcedIn == 1 && s.fighting == 1 && s.enemyMember == 1);
	PT_CHECK(s.party[0].experience > before[0] && s.party[1].experience == before[1]);
	PT_CHECK(s.battle && s.battle->battlers[0].hp < whole);
}

// After a single battle the party keeps each slot's PP, but a slot Mimic filled keeps the party's own move and PP
// (battle-moves.md, Mimic).
void keptAfterMimic() {
	constexpr std::uint16_t kMimic = 102, kTackle = 33, kGrowl = 45;
	Battler entry;
	entry.moves = {kMimic, kTackle, 0, 0};
	entry.pp = {10, 35, 0, 0};
	Battler out = entry;
	out.moves[0] = kGrowl;
	out.pp = {4, 30, 0, 0};
	out.counters = battle::kMimickedFirst;
	wild::keep(entry, out, false);
	PT_CHECK(entry.moves[0] == kMimic && entry.pp[0] == 10 && entry.pp[1] == 30);
	// A berry eaten is gone from the party; an item knocked off is there still (battle-moves-3.md, Knock Off).
	entry.item = kGrowl;
	wild::keep(entry, out, true);
	PT_CHECK(entry.item == kGrowl);
	wild::keep(entry, out, false);
	PT_CHECK(entry.item == 0);
}

// A double battle's bench: a standing holder of an Exp. Share takes its half of each foe, a fallen one nothing
// (battle.md, Items that change the experience).
void sharesInDouble() {
	constexpr std::uint8_t kFoeLevel = 3, kFoe = 2;
	wild::World w = world();
	w.battle.trainers.resize(5);
	w.battle.parties.resize(5);
	w.battle.classGenders = {0, 0, 1};
	w.battle.prizeRates = {0, 0, 25};
	w.battle.trainers[4].trainerClass = 2;
	w.battle.trainers[4].battleKind = 2;
	formats::trainer::Member foe;
	foe.level = kFoeLevel;
	foe.species = kFoe;
	w.battle.parties[4] = {foe, foe};
	w.battle.holds.assign(2, {});
	w.battle.holds[1] = {static_cast<std::uint8_t>(battle::HoldEffect::ExpShare), 0};
	wild::State s = walker(1);
	s.party.assign(4, member(200, 60));
	s.party[2].item = s.party[3].item = 1;
	s.party[3].hp = 0;
	const std::vector<Battler> before = s.party;
	PT_CHECK(wild::beginTrainer(s, w, {.enemy1 = 4}) && s.doubles);
	std::size_t fromBench = 0;
	for (int i = 0; i < 20 && s.doubles; ++i) {
		const auto turn = wild::chooseDouble(s, w, {battle::Choice{0, 1}, battle::Choice{0, 3}});
		PT_CHECK(turn.has_value());
		if (!turn) {
			return;
		}
		for (const auto &g : turn->gains) {
			fromBench += g.battler == battle::kNoBattler && g.member == 2 ? 1u : 0u;
		}
	}
	const std::uint32_t half = w.battle.species[kFoe].experienceYield * kFoeLevel / 7u / 2;
	const auto gained = [&](std::size_t m) { return s.party[m].experience - before[m].experience; };
	PT_CHECK(!s.doubles && s.last == wild::Outcome::Won && fromBench == 2 && half > 1);
	PT_CHECK(gained(0) == 2 * (half / 2 * 3 / 2) && gained(1) == gained(0) && gained(2) == 2 * (half * 3 / 2) && gained(3) == 0);
}

int main() {
	sharesInDouble();
	leavesAsItKnocksOut();
	keptAfterMimic();
	terrains();
	playTime();
	tiles();
	meeting();
	repel();
	pokeRadar();
	sweetScent();
	turnsAndReturn();
	learnsFifth();
	trainers();
	fallPlayedAgain();
	fallsToTheRocks();
	roared();
	fishes();
	respawns();
	saveAndLoad();
	catching();
	marsh();
	healingItems();
	itemPockets();
	moveSurvey();
	doubles();
	passedIn();
	multis();
	wildPair();
	scripted();
	giratinaOrigin();
	gifts();
	eggs();
	return test::finish("wild_test");
}
