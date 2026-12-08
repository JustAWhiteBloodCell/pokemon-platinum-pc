// The battle turn on synthetic moves built here (docs/re/battle.md): the generator, damage with stages and critical
// hits as the harness measured them, the enemy's choice, the turn's draws, refusals, and the state's save and load.
// With PT_ROM and PT_BATTLE_TURNS set (tools/harness/battle_turns.py writes the file), every recorded turn of the
// game is played by the engine from the same state and must end the same; with PT_BATTLE_WILD (battle_wild.py), every
// recorded wild Pokémon is built again from the field's generator and must come out the same; with PT_BATTLE_TRAINER
// (battle_trainer.py), every recorded trainer's first Pokémon is built again from the ROM's trainer data.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "rom/rom.h"
#include "rom_fixture.h"
#include "sim/battle/turn.h"
#include "sim/rng.h"

using namespace pt;
using namespace pt::sim::battle;
using formats::move::Move;
using sim::Lcg;

namespace {

Move mv(std::uint16_t effect, std::uint8_t kind, std::uint8_t power, std::uint8_t type, std::uint8_t accuracy,
        std::int8_t priority = 0) {
	Move m;
	m.effect = effect;
	m.kind = kind;
	m.power = power;
	m.type = type;
	m.accuracy = accuracy;
	m.pp = 30;
	m.priority = priority;
	return m;
}

// Moves numbered as the ROM's, with the fields the harness runs used.
Data data() {
	Data d;
	d.moves.resize(120);
	d.moves[10] = mv(0, 0, 40, 0, 100);
	d.moves[33] = mv(0, 0, 35, 0, 95);
	d.moves[43] = mv(19, 2, 0, 0, 100);
	d.moves[45] = mv(18, 2, 0, 0, 100);
	d.moves[52] = mv(5, 1, 40, 10, 100);  // not the ROM's: a Fire move with a freeze chance, which is not played
	d.moves[84] = mv(effect::paralysisChance, 1, 40, 12, 100);
	d.moves[84].effectChance = 10;
	d.moves[48] = mv(effect::confuse, 2, 0, 0, 55);
	d.moves[98] = mv(103, 0, 40, 0, 100, 1);
	d.moves[99] = mv(0, 0, 40, 0, 100, 1);  // not the ROM's: plain damage at priority +1
	d.moves[110] = mv(11, 2, 0, 11, 0);
	d.moves[101] = mv(effect::neverMiss, 1, 60, 0, 0);  // not the ROM's number: Swift, no accuracy
	d.moves[117] = mv(effect::bide, 0, 1, 0, 0, 1);
	d.moves[112] = mv(211, 2, 0, 14, 0);  // not the ROM's number: Calm Mind
	d.moves[113] = mv(effect::luckyChant, 2, 0, 0, 0);  // not the ROM's number: Lucky Chant
	d.moves[114] = mv(effect::lockOn, 2, 0, 0, 0);       // not the ROM's number: Lock-On
	d.moves[115] = mv(0, 0, 40, 0, 1);           // not the ROM's: plain damage at accuracy 1
	for (const std::size_t self : {110u, 112u, 117u}) {
		d.moves[self].target = target::user;
	}
	d.moves[113].target = target::userSide;
	d.types.rows = {{0, 5, 5}, {0, 6, 20}, {0, 7, 0}};
	d.types.split = 3;
	return d;
}

Battler measured() {  // the stage runs' attacker and defender (battle.md, "Stages")
	Battler b;
	b.level = 50;
	b.attack = b.spAttack = 137;
	b.defence = b.spDefence = 91;
	b.types = {1, 1};
	b.hp = b.maxHp = 999;
	return b;
}

void generator() {
	Lcg r{0};
	PT_CHECK(r.next() == 0 && r.state == 0x6073);
	Lcg s{1};
	PT_CHECK(s.next() == 0x41C6 && s.state == 0x41C6AEE0);
}

void damageAndStages() {
	const Data d = data();
	Battler a = measured(), t = measured();
	t.types = {0, 0};
	auto at = [&](Stage stage, std::uint8_t value, std::uint16_t moveId, bool critical) {
		Battler x = a, y = t;
		(stage == Attack || stage == SpAttack ? x : y).stages[stage] = value;
		auto r = damage(x, y, d.moves[moveId], d.types, critical, 100);
		return r ? int(*r) : -1;
	};
	// Every stage, both classes, as the game did them (Tackle-like power 35, Ember-like power 40).
	const int attack[13] = {7, 8, 9, 11, 13, 17, 25, 36, 48, 59, 71, 83, 94};
	const int defence[13] = {97, 83, 72, 60, 48, 37, 25, 17, 13, 11, 9, 8, 7};
	const int spAttack[13] = {8, 9, 10, 12, 15, 19, 28, 41, 54, 68, 81, 94, 107};
	const int spDefence[13] = {111, 94, 82, 68, 55, 42, 28, 19, 15, 12, 10, 9, 8};
	for (std::uint8_t s = 0; s <= 12; ++s) {
		PT_CHECK(at(Attack, s, 33, false) == attack[s]);
		PT_CHECK(at(Defence, s, 33, false) == defence[s]);
		PT_CHECK(at(SpAttack, s, 52, false) == spAttack[s]);
		PT_CHECK(at(SpDefence, s, 52, false) == spDefence[s]);
	}
	// A critical hit ignores a lowered attack and a raised defence, and keeps the others.
	const std::map<int, int> critAttack{{0, 50}, {3, 50}, {5, 50}, {6, 50}, {7, 72}, {9, 118}, {12, 188}};
	const std::map<int, int> critDefence{{0, 194}, {3, 120}, {5, 74}, {6, 50}, {7, 50}, {9, 50}, {12, 50}};
	for (auto [s, want] : critAttack)
		PT_CHECK(at(Attack, static_cast<std::uint8_t>(s), 33, true) == want);
	for (auto [s, want] : critDefence)
		PT_CHECK(at(Defence, static_cast<std::uint8_t>(s), 33, true) == want);
	// The random factor, same type, and type rows one at a time, rounding down each time.
	auto r85 = damage(a, t, d.moves[33], d.types, false, 85);
	PT_CHECK(r85 && *r85 == 25 * 85 / 100);
	Battler same = a;
	same.types = {0, 3};
	auto stab = damage(same, t, d.moves[33], d.types, false, 100);
	PT_CHECK(stab && *stab == 37);
	Battler two = t;
	two.types = {5, 6};
	auto rows = damage(a, two, d.moves[33], d.types, false, 100);
	PT_CHECK(rows && *rows == 24);  // 25 → 12 → 24, not 25 at once
	Battler immune = t;
	immune.types = {7, 7};
	auto none = damage(a, immune, d.moves[33], d.types, false, 100);
	PT_CHECK(none && *none == 0);
	Battler weak = a;
	weak.level = 1;
	weak.attack = 1;
	Battler resists = t;
	resists.types = {5, 5};
	resists.defence = 999;
	auto least = damage(weak, resists, d.moves[33], d.types, false, 85);
	PT_CHECK(least && *least == 1);
	PT_CHECK(!damage(a, t, d.moves[43], d.types, false, 100));
	PT_CHECK(!damage(a, t, d.moves[33], d.types, false, 84));
}

BattleState wild(std::uint32_t seed) {
	BattleState s;
	s.rng.state = seed;
	Battler p, e;
	p.level = 6;
	p.attack = p.defence = p.spAttack = p.spDefence = 12;
	p.speed = 13;
	p.hp = p.maxHp = 23;
	p.moves = {33, 110, 0, 0};
	p.pp = {35, 40, 0, 0};
	e.level = 3;
	e.attack = e.defence = e.spAttack = e.spDefence = 8;
	e.speed = 7;
	e.hp = e.maxHp = 16;
	e.moves = {33, 45, 0, 0};
	e.pp = {35, 40, 0, 0};
	s.battlers = {p, e};
	return s;
}

std::uint32_t after(std::uint32_t seed, int draws) {
	Lcg r{seed};
	for (int i = 0; i < draws; ++i)
		r.next();
	return r.state;
}

void choices() {
	const Data d = data();
	// Wild: one draw, the value mod the usable moves, in slot order.
	for (std::uint32_t seed : {1u, 0x12345678u, 0xF2A74DE4u}) {
		BattleState s = wild(seed);
		s.battlers[1].moves = {33, 45, 10, 43};
		s.battlers[1].pp = {30, 0, 30, 0};
		Lcg r{seed};
		const std::uint8_t want = (r.next() % 2) * 2;
		auto got = chooseEnemy(s, d);
		PT_CHECK(got && *got == want && s.rng.state == r.state);
	}
	// Trainer, flags 0x23 (0, 1, 5), moves 10, 43, 33, 45: four setup draws, a chance draw for 43 then 45 (low byte
	// >= 100 adds 2), and the tie-break among the top scores.
	for (std::uint32_t seed = 0; seed < 64; ++seed) {
		BattleState s = wild(seed * 0x9E3779B9u);
		s.kind = Kind::Trainer;
		s.aiFlags = 0x23;
		s.battlers[1].moves = {10, 43, 33, 45};
		s.battlers[1].pp = {30, 30, 30, 30};
		Lcg r{s.rng.state};
		for (int i = 0; i < 4; ++i)
			r.next();
		int score[4] = {100, 100, 100, 100};
		score[1] += (r.next() & 0xFF) >= 100 ? 2 : 0;
		score[3] += (r.next() & 0xFF) >= 100 ? 2 : 0;
		const int top = std::max(std::max(score[0], score[1]), std::max(score[2], score[3]));
		std::vector<std::uint8_t> tied;
		for (std::uint8_t i = 0; i < 4; ++i)
			if (score[i] == top)
				tied.push_back(i);
		const std::uint8_t want = tied[r.next() % tied.size()];
		auto got = chooseEnemy(s, d);
		PT_CHECK(got && *got == want && s.rng.state == r.state);
	}
	// Flag 0 at the lowest stage, flag 9, and flags not measured.
	BattleState s = wild(7);
	s.kind = Kind::Trainer;
	s.aiFlags = 1;
	s.battlers[1].moves = {10, 43, 33, 45};
	s.battlers[1].pp = {30, 30, 30, 30};
	s.battlers[0].stages[Defence] = 0;
	for (int i = 0; i < 20; ++i) {
		auto got = chooseEnemy(s, d);
		PT_CHECK(got && *got != 1);
	}
	s.aiFlags = 1u << 11;
	PT_CHECK(!chooseEnemy(s, d));
	s.aiFlags = 1u << 29;
	PT_CHECK(!chooseEnemy(s, d));
	s.aiFlags = 0;
	s.battlers[1].moves[2] = 52;  // an effect the AI is not measured with
	PT_CHECK(!chooseEnemy(s, d));
}

// The trainer's switch-out test before its choice (battle.md, The trainer's switch-out test): with a reserve and a
// super-effective move, a draw % 3 and then a draw % 10 per such move until one is not 0; it ends in a stay.
void switchOut() {
	const Data d = data();
	for (std::uint32_t seed = 0; seed < 64; ++seed) {
		BattleState s = wild(seed * 0x9E3779B9u);
		s.kind = Kind::Trainer;
		s.battlers[0].types = {6, 6};  // Normal is super effective
		s.battlers[1].moves = {10, 43, 33, 45};
		s.battlers[1].pp = {30, 30, 30, 30};
		BattleState with = s;
		with.reserves = 1;
		with.reserve[0].ability = 66;
		with.reserve[0].hp = 10;
		Lcg r{s.rng.state};
		r.next();
		for (int m = 0; m < 4 && r.next() % 10 == 0; ++m) {
		}
		s.rng = r;
		auto want = chooseEnemy(s, d);
		auto got = chooseEnemy(with, d);
		PT_CHECK(want && got && *got == *want && with.rng.state == s.rng.state);
	}
	// No super-effective move: no draw.
	BattleState s = wild(5);
	s.kind = Kind::Trainer;
	s.battlers[1].moves = {10, 43, 33, 45};
	s.battlers[1].pp = {30, 30, 30, 30};
	BattleState none = s;
	none.reserves = 2;
	PT_CHECK(chooseEnemy(s, d) && chooseEnemy(none, d) && none.rng.state == s.rng.state);
	PT_CHECK(load(save(none)) == none);

	// Test h: the player's last move (Normal) has no effect on a reserve of type 7 whose Normal move is super
	// effective against type 6: a draw % 2, 0 switches (refused, not played); else the resist pass draws nothing.
	Data h = d;
	h.moves[60] = mv(0, 0, 40, 1, 100);  // a plain move of a type with no chart row
	BattleState base = wild(9);
	base.kind = Kind::Trainer;
	base.battlers[0].types = {6, 6};
	base.battlers[1].moves = {60, 0, 0, 0};
	base.battlers[1].pp = {30, 0, 0, 0};
	base.reserves = 1;
	base.reserve[0].ability = 1;
	base.reserve[0].types = {7, 7};
	base.reserve[0].moves = {10, 0, 0, 0};
	base.lastMove = 10;
	std::size_t switched = 0, stayed = 0;
	for (std::uint32_t seed = 0; seed < 32; ++seed) {
		BattleState t = base;
		t.rng = Lcg{seed * 0x9E3779B9u};
		Lcg r = t.rng;
		const bool goes = r.next() % 2 == 0;
		BattleState plain = t;
		plain.reserves = 0;
		plain.rng = r;
		auto got = chooseEnemy(t, h);
		auto want = chooseEnemy(plain, h);
		if (goes) {
			PT_CHECK(!got);
			++switched;
		} else {
			PT_CHECK(got && want && *got == *want && t.rng.state == plain.rng.state);
			++stayed;
		}
	}
	PT_CHECK(switched > 0 && stayed > 0);
	// step plays the switch: the reserve comes in, the one out takes its place, and the player's move follows.
	for (std::uint32_t seed = 0; seed < 8; ++seed) {
		BattleState t = base;
		t.rng = Lcg{seed * 0x9E3779B9u};
		t.reserve[0].species = 7;
		t.reserve[0].hp = t.reserve[0].maxHp = 30;
		t.reserve[0].speed = 3;
		t.reserve[0].defence = t.reserve[0].spDefence = 10;
		t.reserveMember[0] = 1;
		t.battlers[0].speed = 5;
		const Battler out = t.battlers[1];
		Lcg r = t.rng;
		if (r.next() % 2 != 0)
			continue;
		auto turn = step(t, {.player = {Choice{.slot = 0}}}, h);
		PT_CHECK(turn && turn->enemySwitched == 1 && t.battlers[1].species == 7 && t.enemyMember == 1);
		PT_CHECK(t.reserves == 1 && t.reserve[0].species == out.species && t.reserveMember[0] == 0 && t.lastMove != 0);
		PT_CHECK(turn && turn->actions.size() == 1 && turn->actions[0].battler == 0);
	}
	// No draw: with no last move, or test g with stages raised by 4.
	for (const auto change : {+[](BattleState &x) { x.lastMove = 0; },
	                          +[](BattleState &x) { x.battlers[1].stages[Attack] = 8, x.battlers[1].stages[Speed] = 8; }}) {
		BattleState t = base;
		change(t);
		BattleState plain = t;
		plain.reserves = 0;
		PT_CHECK(chooseEnemy(t, h) && chooseEnemy(plain, h) && t.rng.state == plain.rng.state);
	}
	// Refused: the last move unknown after a switch, two moves with no effect (test c), the player's Shadow Tag.
	BattleState unknown = base;
	unknown.lastMoveUnknown = true;
	PT_CHECK(!chooseEnemy(unknown, h));
	BattleState useless = base;
	useless.battlers[0].types = {7, 7};
	useless.battlers[1].moves = {10, 33, 0, 0};
	useless.battlers[1].pp = {30, 30, 0, 0};
	PT_CHECK(!chooseEnemy(useless, h));
	BattleState trapped = none;
	trapped.battlers[0].ability = 23;
	PT_CHECK(!chooseEnemy(trapped, d));
}

void turns() {
	const Data d = data();
	// Wild, two damaging moves: 1 choice + 4 + (crit, random, accuracy, 4) twice + 2 = 21 draws.
	BattleState s = wild(0x12345678);
	s.battlers[1].moves = {33, 0, 0, 0};
	s.battlers[1].pp = {35, 0, 0, 0};
	auto t = step(s, {}, d);
	PT_CHECK(t && t->actions.size() == 2 && t->actions[0].hit && t->actions[1].hit &&
	         s.rng.state == after(0x12345678, 21) && s.turns == 1);
	PT_CHECK(t && t->actions[0].battler == 0 && s.battlers[0].pp[0] == 34 && s.battlers[1].pp[0] == 34);
	// A miss is followed by one pair, not two.
	for (std::uint32_t seed = 0; seed < 200; ++seed) {
		BattleState m = wild(seed);
		m.battlers[1].moves = {33, 0, 0, 0};
		m.battlers[1].pp = {35, 0, 0, 0};
		auto mt = step(m, {}, d);
		PT_CHECK(mt.has_value());
		if (!mt || m.over)
			continue;
		PT_CHECK(m.rng.state == after(seed, 1 + 4 + 3 + (mt->actions[0].hit ? 4 : 2) + 3 +
		                                           (mt->actions[1].hit ? 4 : 2) + 2));
	}
	// Without critical-hit draws (the first trainer battle): 19.
	BattleState n = wild(0x12345678);
	n.criticals = false;
	n.battlers[1].moves = {33, 0, 0, 0};
	n.battlers[1].pp = {35, 0, 0, 0};
	auto nt = step(n, {}, d);
	PT_CHECK(nt && nt->actions[0].hit && nt->actions[1].hit && n.rng.state == after(0x12345678, 19));
	// A stat-lowering move draws for accuracy only; it lowers the stage when it hits.
	BattleState g = wild(0xF2A74DE4);
	auto gt = step(g, {.player = {Choice{.slot = 0}}, .enemySlot = 1}, d);
	PT_CHECK(gt && gt->actions.size() == 2 && gt->actions[1].move == 45);
	PT_CHECK(gt && g.rng.state == after(0xF2A74DE4, 1 + 4 + (gt->actions[0].hit ? 7 : 5) + (gt->actions[1].hit ? 5 : 3) + 2));
	PT_CHECK(gt && g.battlers[0].stages[Attack] == (gt->actions[1].hit ? 5 : 6));
	// Swift draws no accuracy: it hits at the lowest accuracy against the highest evasion (battle.md, Swift).
	for (std::uint32_t seed = 0; seed < 50; ++seed) {
		BattleState w = wild(seed);
		w.battlers[0].moves = {101, 0, 0, 0};
		w.battlers[0].stages[Accuracy] = 0;
		w.battlers[1].stages[Evasion] = 12;
		w.battlers[1].moves = {33, 0, 0, 0};
		w.battlers[1].pp = {35, 0, 0, 0};
		w.battlers[0].hp = w.battlers[0].maxHp = w.battlers[1].hp = w.battlers[1].maxHp = 200;
		auto wt = step(w, {}, d);
		PT_CHECK(wt && wt->actions.size() == 2 && wt->actions[0].move == 101 && wt->actions[0].hit);
		if (wt && wt->actions.size() == 2)
			PT_CHECK(w.rng.state == after(seed, 1 + 4 + 6 + 3 + (wt->actions[1].hit ? 4 : 2) + 2));
	}
	// Priority before speed.
	BattleState q = wild(3);
	q.battlers[1].moves = {99, 0, 0, 0};
	q.battlers[1].pp = {30, 0, 0, 0};
	auto qt = step(q, {}, d);
	PT_CHECK(qt && qt->actions[0].battler == 1);
	// Equal speeds: a draw after the choice, even the player first, then one before each move, and three around the
	// closing pair: 21 + 5 draws when both hit.
	int even = 0, odd = 0;
	for (std::uint32_t seed = 0; seed < 200; ++seed) {
		BattleState tie = wild(seed);
		tie.battlers[1].speed = tie.battlers[0].speed;
		tie.battlers[0].hp = tie.battlers[0].maxHp = tie.battlers[1].hp = tie.battlers[1].maxHp = 999;
		tie.battlers[1].moves = {33, 0, 0, 0};
		tie.battlers[1].pp = {35, 0, 0, 0};
		auto tt = step(tie, {}, d);
		PT_CHECK(tt && tt->actions.size() == 2);
		if (!tt || tt->actions.size() != 2)
			continue;
		Lcg r{seed};
		r.next();
		const bool playerFirst = r.next() % 2 == 0;
		(playerFirst ? even : odd) += 1;
		PT_CHECK(tt->actions[0].battler == (playerFirst ? 0 : 1));
		PT_CHECK(tie.rng.state == after(seed, 1 + 1 + 4 + 1 + 3 + (tt->actions[0].hit ? 4 : 2) + 1 + 3 +
		                                          (tt->actions[1].hit ? 4 : 2) + 2 + 2 + 1));
	}
	PT_CHECK(even > 50 && odd > 50);
	// A battle's start with equal speeds draws once more before the ability pass and once after.
	BattleState started = begin(Kind::Wild, wild(0).battlers[0], wild(0).battlers[0], 0x310CFF19, true);
	PT_CHECK(started.rng.state == after(0x310CFF19, 8));
	PT_CHECK(begin(Kind::Wild, wild(0).battlers[0], wild(0).battlers[1], 0x310CFF19, true).rng.state ==
	         after(0x310CFF19, 6));
	// Equal speeds with moves of different priority: the priority goes first, with no tie draw after the choice.
	BattleState tieQuick = wild(3);
	tieQuick.battlers[1].speed = tieQuick.battlers[0].speed;
	tieQuick.battlers[1].moves = {99, 0, 0, 0};
	tieQuick.battlers[1].pp = {30, 0, 0, 0};
	auto quick = step(tieQuick, {}, d);
	PT_CHECK(quick && !quick->actions.empty() && quick->actions[0].battler == 1);
	// Refused: an unmeasured effect, a forced slot without a move, a slot without PP, a finished battle.
	BattleState eff = wild(3);
	eff.battlers[0].moves[0] = 52;
	PT_CHECK(!step(eff, {}, d));
	BattleState forced = wild(3);
	PT_CHECK(!step(forced, {.player = {Choice{.slot = 0}}, .enemySlot = 2}, d));
	PT_CHECK(!step(forced, {.player = {Choice{.slot = 2}}}, d));
	BattleState ko = wild(3);
	ko.battlers[1].hp = 1;
	ko.battlers[1].moves = {33, 0, 0, 0};
	ko.battlers[1].pp = {35, 0, 0, 0};
	for (int i = 0; i < 30 && !ko.over; ++i)
		PT_CHECK(step(ko, {}, d).has_value());
	PT_CHECK(ko.over && ko.battlers[1].hp == 0 && !step(ko, {}, d));
}

// Paralysis (battle.md, Paralysis): the chance draw after a hit, a quarter of the speed, and a draw before each move of
// a paralysed battler that stops it one time in four, its PP kept.
void paralysis() {
	const Data d = data();
	int paralysedSeeds = 0, stopped = 0;
	for (std::uint32_t seed = 0; seed < 300; ++seed) {
		BattleState s = wild(seed);
		s.battlers[0].moves = {84, 0, 0, 0};
		s.battlers[0].pp = {30, 0, 0, 0};
		s.battlers[1].hp = s.battlers[1].maxHp = 999;
		s.battlers[1].moves = {33, 0, 0, 0};
		s.battlers[1].pp = {35, 0, 0, 0};
		auto t = step(s, {}, d);
		PT_CHECK(t && !t->actions.empty());
		if (!t || t->actions.empty())
			continue;
		const Action &shock = t->actions[0];
		Lcg r{after(seed, 1 + 4 + 3)};
		const bool chance = shock.hit && r.next() % 100 < 10;
		PT_CHECK(shock.paralysedTarget == chance && (s.battlers[1].status == paralysed) == chance);
		// Paralysed by the hit, the Starly draws before its own move the same turn; stopped, one pair follows.
		const bool stoppedNow = t->fullyParalysed[1];
		PT_CHECK(t->actions.size() == (stoppedNow ? 1u : 2u) && (!stoppedNow || chance));
		const int enemyDraws = (chance ? 1 : 0) + (stoppedNow ? 2 : 3 + (t->actions[1].hit ? 4 : 2));
		PT_CHECK(s.rng.state == after(seed, 1 + 4 + 3 + (shock.hit ? 5 : 2) + enemyDraws + 2));
		stopped += stoppedNow;
		PT_CHECK(!stoppedNow || s.battlers[1].pp[0] == 35);
		paralysedSeeds += chance;
		// Next turn the paralysed Starly is slower than the player still, and may be stopped.
		if (!chance)
			continue;
		const std::uint32_t at = s.rng.state;
		auto next = step(s, {}, d);
		PT_CHECK(next.has_value());
		if (!next)
			continue;
		stopped += next->fullyParalysed[1];
		PT_CHECK(next->actions.size() == (next->fullyParalysed[1] ? 1u : 2u) && at != s.rng.state);
	}
	PT_CHECK(paralysedSeeds > 10 && stopped > 0);
	// The quartered speed puts a faster battler last.
	BattleState q = wild(5);
	q.battlers[1].speed = 40;
	q.battlers[1].status = paralysed;
	q.battlers[1].hp = q.battlers[1].maxHp = 999;
	auto qt = step(q, {}, d);
	PT_CHECK(qt && !qt->actions.empty() && qt->actions[0].battler == 0);
	Battler fast;
	fast.speed = 41;
	fast.status = paralysed;
	PT_CHECK(orderSpeed(fast) == 10);
	// Refused: another status, a run with a status, paralysis through Limber.
	BattleState toxic = wild(5);
	toxic.battlers[1].status = 0x80;
	PT_CHECK(!step(toxic, {}, d));
	BattleState running = wild(5);
	running.battlers[0].status = paralysed;
	PT_CHECK(!step(running, {.run = true}, d));
	int limberRefused = 0;
	for (std::uint32_t seed = 0; seed < 300; ++seed) {
		BattleState l = wild(seed);
		l.battlers[0].moves = {84, 0, 0, 0};
		l.battlers[0].pp = {30, 0, 0, 0};
		l.battlers[1].hp = l.battlers[1].maxHp = 999;
		l.battlers[1].ability = 7;
		limberRefused += !step(l, {}, d);
	}
	PT_CHECK(limberRefused > 10);
	// The status word is kept by save and load.
	BattleState kept = wild(5);
	kept.battlers[0].status = paralysed;
	auto back = load(save(kept));
	PT_CHECK(back && back->battlers[0].status == paralysed);
}

// Confusion (battle.md, Confusion): a length of 2-5 drawn once, a counter that falls before each move, a coin while it
// lasts and a self-hit of power 40 on an even coin, then Supersonic on a confused target, and the refusals.
void confusion() {
	const Data d = data();
	std::array<int, 6> lengths{};
	for (std::uint32_t seed = 0; seed < 64; ++seed) {
		Battler b;
		Lcg r{seed};
		PT_CHECK(confuseTarget(r, b).has_value() && r.state == after(seed, 1));
		PT_CHECK(b.condition >= 2 && b.condition <= 5);
		lengths[std::min<std::size_t>(b.condition, 5)] += 1;
	}
	PT_CHECK(lengths[2] > 0 && lengths[3] > 0 && lengths[4] > 0 && lengths[5] > 0);
	Battler own;
	own.ability = 20;
	Lcg r0{1};
	PT_CHECK(!confuseTarget(r0, own));
	int hurt = 0, acted = 0;
	for (std::uint32_t seed = 0; seed < 64; ++seed) {
		Battler b;
		b.level = 10;
		b.attack = b.defence = 20;
		b.hp = b.maxHp = 100;
		b.condition = 1;  // the last turn: snaps out without a draw
		Lcg r{seed};
		auto out = hurtsItself(r, b, d.types);
		PT_CHECK(out && !*out && b.condition == 0 && r.state == seed);
		b.condition = 3;
		auto in = hurtsItself(r, b, d.types);
		PT_CHECK(in.has_value() && b.condition == 2);
		Lcg coin{seed};
		const bool even = coin.next() % 2 == 0;
		const auto random = 100u - coin.next() % 16u;
		PT_CHECK(in && *in == even && r.state == after(seed, even ? 2 : 1));
		if (even) {
			// (10 * 2 / 5 + 2) * 40 * 20 / 20 / 50 + 2 = 6, by the random factor; no type and no critical hit.
			PT_CHECK(b.hp == 100 - 6 * random / 100);
			hurt += 1;
		} else {
			PT_CHECK(b.hp == 100);
			acted += 1;
		}
	}
	PT_CHECK(hurt > 10 && acted > 10);
	Battler weak;
	weak.level = 10;
	weak.attack = weak.defence = 20;
	weak.hp = weak.maxHp = 1;
	weak.condition = 5;
	int knockedOut = 0;
	for (std::uint32_t seed = 0; seed < 16; ++seed) {
		Battler w = weak;
		Lcg r{seed};
		knockedOut += !hurtsItself(r, w, d.types);
	}
	PT_CHECK(knockedOut > 0);
	// Supersonic on a confused Starly: it lands, nothing changes, and a miss's draws follow.
	int failed = 0;
	for (std::uint32_t seed = 0; seed < 64; ++seed) {
		BattleState s = wild(seed);
		s.battlers[0].moves = {48, 0, 0, 0};
		s.battlers[0].pp = {20, 0, 0, 0};
		s.battlers[1].condition = 5;
		auto t = step(s, {}, d);
		PT_CHECK(t.has_value());
		if (!t || t->actions.empty() || t->actions[0].battler != 0)
			continue;
		PT_CHECK(!t->actions[0].confusedTarget && s.battlers[1].condition <= 4);
		failed += t->actions[0].hit;
	}
	PT_CHECK(failed > 10);
	// Refused: another condition bit, confused and paralysed, a run while confused.
	BattleState other = wild(5);
	other.battlers[1].condition = 0x400;
	PT_CHECK(!step(other, {}, d));
	BattleState both = wild(5);
	both.battlers[1].condition = 3;
	both.battlers[1].status = paralysed;
	PT_CHECK(!step(both, {}, d));
	BattleState running = wild(5);
	running.battlers[0].condition = 3;
	PT_CHECK(!step(running, {.run = true}, d));
	// The condition word is kept by save and load.
	BattleState kept = wild(5);
	kept.battlers[1].condition = 4;
	auto back = load(save(kept));
	PT_CHECK(back && back->battlers[1].condition == 4);
}

// Drain (battle.md, Drain): half the HP the target lost, at least 1, up to the user's maximum.
void drainHeal() {
	Battler user;
	user.hp = 50;
	user.maxHp = 60;
	PT_CHECK(drained(user, 9) == 4 && drained(user, 1) == 1 && drained(user, 0) == 1 && drained(user, 30) == 10);
	user.hp = 60;
	PT_CHECK(drained(user, 8) == 0);
}

// Sleep (battle.md, Sleep): a length of 2-5 drawn once, the counter falling with no draw before each move, a wake and
// a move at 0; Thunder Wave and Hypnosis fail on a battler with a status.
void sleepAndWave() {
	const Data d = data();
	formats::move::Move hypnosis{.effect = effect::putToSleep, .kind = 2, .accuracy = 60};
	formats::move::Move wave{.effect = effect::paralyse, .kind = 2, .type = 13, .accuracy = 100};
	for (std::uint32_t seed = 0; seed < 32; ++seed) {
		Battler b;
		Lcg r{seed};
		auto put = inflict(r, b, hypnosis, d.types);
		PT_CHECK(put && *put && r.state == after(seed, 1));
		const std::uint32_t length = b.status;
		PT_CHECK(length >= 2 && length <= 5);
		for (std::uint32_t turn = 1; turn < length; ++turn)
			PT_CHECK(sleeps(b));
		PT_CHECK(!sleeps(b) && b.status == 0 && !sleeps(b));
		Lcg again{seed};
		Battler para;
		para.status = paralysed;
		auto failed = inflict(again, para, hypnosis, d.types);
		PT_CHECK(failed && !*failed && again.state == seed && para.status == paralysed);
		Battler fresh;
		auto shocked = inflict(again, fresh, wave, d.types);
		PT_CHECK(shocked && *shocked && fresh.status == paralysed && again.state == seed);
	}
	Battler insomniac;
	insomniac.ability = 15;
	Lcg r{1};
	PT_CHECK(!inflict(r, insomniac, hypnosis, d.types));
}

// Burn and poison (battle.md, Burn and poison): one draw for the chance, made for a fainted target too; no status on
// a battler that has one or whose type keeps it off; an eighth of the maximum HP at the turn's end, at least 1; a
// burned attacker's physical damage halved before the 2 is added.
void burnAndPoison() {
	const Data d = data();
	Move ember = mv(effect::burnChance, 1, 40, 10, 100);
	ember.effectChance = 10;
	Move sting = mv(effect::poisonChance, 0, 15, 3, 100);
	sting.effectChance = 30;
	int burns = 0;
	for (std::uint32_t seed = 0; seed < 200; ++seed) {
		Battler user, target;
		target.hp = target.maxHp = 40;
		Lcg r{seed};
		auto got = chanceToBurnOrPoison(r, user, target, ember);
		const bool expected = Lcg{seed}.next() % 100 < 10;
		PT_CHECK(got && *got == expected && r.state == after(seed, 1) && target.status == (expected ? burned : 0u));
		burns += expected;
		Battler fire = target, steel = target, sleeping = target, down = target;
		fire.status = steel.status = sleeping.status = down.status = 0;
		fire.types = {10, 10};
		steel.types = {8, 8};
		sleeping.status = 2;
		down.hp = 0;
		for (auto [b, m] : {std::pair{&fire, &ember}, {&steel, &sting}, {&sleeping, &sting}, {&down, &sting}}) {
			const std::uint32_t was = b->status;
			Lcg q{seed};
			auto none = chanceToBurnOrPoison(q, user, *b, *m);
			PT_CHECK(none && !*none && q.state == after(seed, 1) && b->status == was);
		}
	}
	PT_CHECK(burns > 5 && burns < 40);
	Battler hurt;
	hurt.hp = hurt.maxHp = 7;
	PT_CHECK(residual(hurt) == 0);
	hurt.status = poisoned;
	PT_CHECK(residual(hurt) == 1);
	hurt.status = burned;
	hurt.maxHp = 80;
	PT_CHECK(residual(hurt) == 10);
	hurt.hp = 0;
	PT_CHECK(residual(hurt) == 0);
	Battler attacker = measured(), defender = measured();
	const Move tackle = mv(0, 0, 35, 0, 95);
	auto plain = damage(attacker, defender, tackle, d.types, false, 100);
	attacker.status = burned;
	auto halved = damage(attacker, defender, tackle, d.types, false, 100);
	const Move special = mv(0, 1, 40, 0, 100);
	auto unburnedSpecial = damage(measured(), defender, special, d.types, false, 100);
	auto burnedSpecial = damage(attacker, defender, special, d.types, false, 100);
	const std::uint64_t base = (50 * 2u / 5 + 2) * 35 * 137 / 91 / 50;
	PT_CHECK(plain && halved && *plain == base + 2 && *halved == base / 2 + 2);
	PT_CHECK(unburnedSpecial && burnedSpecial && *unburnedSpecial == *burnedSpecial);
	attacker.ability = 62;  // Guts
	PT_CHECK(!damage(attacker, defender, tackle, d.types, false, 100));
	// A double battle's spread move: 3/4 of the base, after the burn's half, before the 2 (battle.md, Double battles).
	auto spread = damage(measured(), defender, tackle, d.types, false, 100, true);
	attacker.ability = 0;
	auto burnedSpread = damage(attacker, defender, tackle, d.types, false, 100, true);
	PT_CHECK(spread && *spread == base * 3 / 4 + 2 && burnedSpread && *burnedSpread == base / 2 * 3 / 4 + 2);
}

// Stat drops by chance (battle.md, Stat drops by chance): one draw after a hit, below the chance lowers the effect's
// stage by 1; none at stage 0, on a fallen target, or Keen Eye's accuracy; Clear Body is refused.
void dropsByChance() {
	Move acid = mv(72, 1, 40, 3, 100);
	acid.effectChance = 10;
	int drops = 0;
	for (std::uint32_t seed = 0; seed < 200; ++seed) {
		Battler user, target;
		target.hp = 10;
		Lcg r{seed};
		auto lowered = chanceToLower(r, user, target, acid);
		const bool expect = Lcg{seed}.next() % 100 < 10;
		PT_CHECK(lowered && *lowered == expect && r.state == after(seed, 1));
		PT_CHECK(target.stages[SpDefence] == (expect ? 5 : 6));
		drops += expect;
	}
	PT_CHECK(drops > 0);
	Move mud = mv(73, 1, 20, 4, 100);
	mud.effectChance = 100;
	Battler user, target;
	target.hp = 10;
	target.stages[Accuracy] = 0;
	Lcg r{7};
	PT_CHECK(chanceToLower(r, user, target, mud) == false && target.stages[Accuracy] == 0 && r.state == after(7, 1));
	target.stages[Accuracy] = 6;
	target.ability = 51;  // Keen Eye
	PT_CHECK(chanceToLower(r, user, target, mud) == false && target.stages[Accuracy] == 6);
	target.ability = 0;
	target.hp = 0;
	PT_CHECK(chanceToLower(r, user, target, mud) == false && target.stages[Accuracy] == 6);
	target.hp = 10;
	target.ability = 29;  // Clear Body
	PT_CHECK(!chanceToLower(r, user, target, mud).has_value());
}

// Bide (battle.md, Bide): one PP, the lock and a counter of 2; the next turn stores; the third deals twice the
// damage taken since, and a full paralysis ends it.
void bideTurns3() {
	const Data d = data();
	for (std::uint32_t seed = 0; seed < 40; ++seed) {
		BattleState s = wild(seed);
		s.battlers[0].moves = {117, 33, 0, 0};
		s.battlers[0].hp = s.battlers[0].maxHp = 200;
		s.battlers[1].hp = s.battlers[1].maxHp = 200;
		auto t1 = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t1 && (s.battlers[0].condition & (bideLock | bideTurns)) == (bideLock | 0x200) && s.battlers[0].pp[0] == 34);
		auto t2 = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t2 && (s.battlers[0].condition & bideTurns) == 0x100 && s.battlers[0].pp[0] == 34);
		const std::uint16_t taken = static_cast<std::uint16_t>(200 - s.battlers[0].hp);
		auto t3 = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t3 && s.battlers[0].condition == 0 && t3->actions[0].battler == 0);
		PT_CHECK(t3 && t3->actions[0].damage == 2 * taken && s.battlers[1].hp == 200 - 2 * taken);
	}
	BattleState stopped = wild(3);
	stopped.battlers[0].moves = {117, 33, 0, 0};
	stopped.battlers[0].condition = bideLock | 0x200;
	stopped.battlers[0].status = paralysed;
	int ended = 0;
	for (std::uint32_t seed = 0; seed < 40; ++seed) {
		BattleState s = stopped;
		s.rng.state = seed;
		auto t = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t.has_value());
		ended += t && t->fullyParalysed[0];
		PT_CHECK(!t || (s.battlers[0].condition == 0) == t->fullyParalysed[0]);
	}
	PT_CHECK(ended > 0);
}

// Calm Mind (battle.md, Stat stages): special attack and special defence +1 each, one at the limit not stopping the
// other.
void calmMind() {
	const Data d = data();
	for (const auto &[spa, spd, wantA, wantD] : std::array<std::array<std::uint8_t, 4>, 4>{
	         {{6, 6, 7, 7}, {6, 12, 7, 12}, {12, 6, 12, 7}, {12, 12, 12, 12}}}) {
		BattleState s = wild(5);
		s.battlers[0].moves = {112, 0, 0, 0};
		s.battlers[0].stages[SpAttack] = spa;
		s.battlers[0].stages[SpDefence] = spd;
		auto t = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t && s.battlers[0].stages[SpAttack] == wantA && s.battlers[0].stages[SpDefence] == wantD);
	}
}

// Lucky Chant (battle.md, Lucky Chant): 5 turns on the user's side, counted down at each turn's end; used again
// while it lasts, it fails.
void luckyChantTurns() {
	const Data d = data();
	BattleState s = wild(9);
	s.battlers[0].moves = {113, 0, 0, 0};
	auto first = step(s, {.enemySlot = 0}, d);
	PT_CHECK(first && s.chant[0] == 4 && s.chant[1] == 0);
	auto again = step(s, {.enemySlot = 0}, d);
	PT_CHECK(again && s.chant[0] == 3);
	for (int i = 0; i < 3; ++i)
		PT_CHECK(step(s, {.enemySlot = 0}, d).has_value());
	PT_CHECK(s.chant[0] == 0);
	PT_CHECK(step(s, {.enemySlot = 0}, d) && s.chant[0] == 4);
}

// Lock-On (battle.md, Lock-On): the next turn the user's move hits whatever its accuracy draw; then it has ended.
void lockOnTurns() {
	const Data d = data();
	int hitLocked = 0, hitAfter = 0;
	for (std::uint32_t seed = 0; seed < 20; ++seed) {
		BattleState s = wild(seed);
		s.battlers[0].moves = {114, 115, 0, 0};
		s.battlers[0].pp = {30, 30, 0, 0};
		s.battlers[0].hp = s.battlers[0].maxHp = s.battlers[1].hp = s.battlers[1].maxHp = 300;
		auto lock = step(s, {.player = {Choice{.slot = 0}}, .enemySlot = 0}, d);
		PT_CHECK(lock && s.locked[1] == 1 && s.locked[0] == 0);
		auto locked = step(s, {.player = {Choice{.slot = 1}}, .enemySlot = 0}, d);
		PT_CHECK(locked && s.locked[1] == 0);
		for (const Action &a : locked ? locked->actions : std::vector<Action>{})
			hitLocked += a.battler == 0 && a.hit;
		auto after = step(s, {.player = {Choice{.slot = 1}}, .enemySlot = 0}, d);
		for (const Action &a : after ? after->actions : std::vector<Action>{})
			hitAfter += a.battler == 0 && a.hit;
	}
	PT_CHECK(hitLocked == 20 && hitAfter < 5);
}

// Freeze (battle.md, Freeze): one draw at the frozen battler's move, r % 5 == 0 thaws; Flame Wheel thaws it whatever
// the draw. Ice Fang's chance draws before the target's HP, status and type are read.
void freezing() {
	const Move plain{.effect = 0, .kind = 0, .power = 40}, wheel{.effect = effect::burnAndThaw, .kind = 0, .power = 60};
	const Move fang{.effect = effect::iceFang, .kind = 0, .power = 65, .type = 15, .effectChance = 10};
	int thawed = 0;
	for (std::uint32_t seed = 0; seed < 64; ++seed) {
		Battler b;
		b.status = freezeBit;
		Lcg r{seed};
		const bool stays = staysFrozen(r, b, plain);
		PT_CHECK(r.state == after(seed, 1) && stays == (Lcg{seed}.next() % 5 != 0) && ((b.status & freezeBit) != 0) == stays);
		thawed += !stays;
		Battler w;
		w.status = freezeBit;
		Lcg rw{seed};
		PT_CHECK(!staysFrozen(rw, w, wheel) && rw.state == after(seed, 1) && w.status == 0);
		Battler awake;
		Lcg none{seed};
		PT_CHECK(!staysFrozen(none, awake, plain) && none.state == seed);

		Battler user, target, ice, down, burnt;
		target.hp = ice.hp = burnt.hp = 10;
		ice.types = {15, 15};
		burnt.status = burned;
		const bool chance = Lcg{seed}.next() % 100 < 10;
		for (Battler *t : {&target, &ice, &down, &burnt}) {
			Lcg rf{seed};
			auto frozen = chanceToFreeze(rf, user, *t, fang);
			PT_CHECK(frozen && rf.state == after(seed, 1) && *frozen == (chance && t == &target));
		}
		PT_CHECK(((target.status & freezeBit) != 0) == chance && ice.status == 0 && burnt.status == burned);
	}
	PT_CHECK(thawed > 0 && thawed < 64);
}

// Wrap and Bind (battle.md, Wrap and Bind): one draw, r % 4 + 3, into the condition's bits 13-15, none for a target
// already held or down; at each turn end the counter falls and, while not 0, a sixteenth of the maximum HP is lost.
void wrapAndBind() {
	for (std::uint32_t seed = 0; seed < 64; ++seed) {
		Battler b;
		b.hp = b.maxHp = 15;
		Lcg r{seed};
		hold(r, b);
		const std::uint32_t turns = (b.condition & trapTurns) >> 13;
		PT_CHECK(r.state == after(seed, 1) && turns == Lcg{seed}.next() % 4u + 3u);
		hold(r, b);
		PT_CHECK(r.state == after(seed, 1) && (b.condition & trapTurns) >> 13 == turns);
		int losses = 0;
		for (std::uint32_t end = 1; end <= turns; ++end) {
			auto lost = squeeze(b);
			PT_CHECK(lost.has_value());
			if (lost && *lost > 0) {
				++losses;
				PT_CHECK(*lost == 1);  // 15 / 16 rounds to 0: at least 1
			}
		}
		PT_CHECK(losses == static_cast<int>(turns) - 1 && (b.condition & trapTurns) == 0);
	}
	Battler down;
	Lcg r{7};
	hold(r, down);
	PT_CHECK(r.state == 7 && down.condition == 0);
	Battler big;
	big.hp = big.maxHp = 80;
	big.condition = 3u << 13;
	auto lost = squeeze(big);
	PT_CHECK(lost && *lost == 5);
	big.ability = 98;  // Magic Guard
	PT_CHECK(!squeeze(big));
}

// The generator's state `draws` draws before `state`.
std::uint32_t before(std::uint32_t state, int draws) {
	constexpr std::uint32_t inverse = 0xEEB9EB65;  // of 0x41C64E6D mod 2^32
	for (int i = 0; i < draws; ++i)
		state = (state - 0x6073u) * inverse;
	return state;
}

// Running (battle.md, Running): faster or Run Away gets away with no draw; slower, the sixth draw of the turn (after
// the choice and the four opening ones) mod 256 against speed × 128 / the foe's + 30 × tries, kept to a byte.
void running() {
	const Data d = data();
	auto slow = [](std::uint32_t seed) {
		BattleState s = wild(seed);
		s.battlers[0].speed = 50;
		s.battlers[1].speed = 100;
		s.battlers[1].moves = {33, 0, 0, 0};
		s.battlers[1].pp = {35, 0, 0, 0};
		return s;
	};
	auto drawing = [](std::uint16_t value) { return before(std::uint32_t{value} << 16 | 0x1234, 6); };
	BattleState s = slow(drawing(0x013F));  // 63: below 64
	auto t = step(s, {.run = true}, d);
	PT_CHECK(t && t->actions.empty() && s.over && s.ran && s.escapes == 1 && s.rng.state == (0x013Fu << 16 | 0x1234));
	PT_CHECK(!step(s, {.run = true}, d));  // over

	BattleState f = slow(drawing(0x0040));  // 64 fails: the enemy moves, then the closing pair
	t = step(f, {.run = true}, d);
	PT_CHECK(t && t->actions.size() == 1 && t->actions[0].battler == 1 && !f.ran && f.escapes == 1 && f.turns == 1);
	PT_CHECK(t && f.rng.state == after(0x0040u << 16 | 0x1234, 2 + 3 + (t->actions[0].hit ? 4 : 2) + 2));

	BattleState wrap = slow(drawing(0x0011));  // 64 + 30 × 7 = 274, 18 as a byte
	wrap.escapes = 7;
	PT_CHECK(step(wrap, {.run = true}, d) && wrap.ran);
	wrap = slow(drawing(0x0012));
	wrap.escapes = 7;
	PT_CHECK(step(wrap, {.run = true}, d) && !wrap.ran && wrap.escapes == 8);

	BattleState away = slow(0x5EED);
	away.battlers[0].ability = ability::runAway;
	PT_CHECK(step(away, {.run = true}, d) && away.ran && away.escapes == 0 && away.rng.state == after(0x5EED, 5));
	BattleState fast = slow(0x5EED);
	fast.battlers[0].speed = 101;
	PT_CHECK(step(fast, {.run = true}, d) && fast.ran && fast.rng.state == after(0x5EED, 5));
	auto loaded = load(save(fast));
	PT_CHECK(loaded && *loaded == fast);

	BattleState tie = slow(0x5EED);
	tie.battlers[0].speed = 100;
	PT_CHECK(!step(tie, {.run = true}, d));
	BattleState trainer = slow(0x5EED);
	trainer.kind = Kind::Trainer;
	PT_CHECK(!step(trainer, {.run = true}, d));
}

// Catching (battle.md, Catching): the catch value and the shake threshold as the harness measured them, a draw a
// shake until one fails, a Master Ball that catches whatever its draws, and no draw at a value of 255 or more.
void catching() {
	Data d = data();
	d.species.resize(400);
	d.species[396].catchRate = 255;
	Battler foe;
	foe.species = 396;
	foe.maxHp = 16;
	auto value = [&](std::uint16_t hp, std::uint16_t ball, std::uint32_t status = 0) {
		foe.hp = hp;
		auto v = catchValue(foe, ball, 255, status);
		return v ? *v : 0xFFFFFFFFu;
	};
	PT_CHECK(value(16, pokeBall) == 85 && value(8, pokeBall) == 170 && value(1, pokeBall) == 244);
	PT_CHECK(value(13, greatBall) == 175 && value(12, ultraBall) == 255 && value(16, ultraBall) == 170);
	PT_CHECK(value(12, pokeBall, 1) == 2 * 127 && value(16, pokeBall, freezeBit) == 170 && value(16, pokeBall, 0x40) == 127);
	PT_CHECK(value(16, 6) == 0xFFFFFFFFu);  // a Net Ball: not measured
	foe.hp = 14;
	auto onix = catchValue(foe, greatBall, 45, 0);  // 45 × 15 ÷ 10 = 67 first: 67 × 20 ÷ 48 = 27, not 28
	PT_CHECK(onix && *onix == 27 && shakeThreshold(27) == 0x9248);
	foe.maxHp = 0;
	PT_CHECK(!catchValue(foe, pokeBall, 255, 0));
	PT_CHECK(shakeThreshold(85) == 0xC30B && shakeThreshold(170) == 0xF0F0 && shakeThreshold(233) == 0xFFFF);
	PT_CHECK(shakeThreshold(95) == 0xCCCC && shakeThreshold(116) == 0xD793 && shakeThreshold(138) == 0xE38D);
	PT_CHECK(shakeThreshold(1) == 0x4103 && shakeThreshold(0) == 0x4103);

	auto ready = [&](std::uint32_t seed) {
		BattleState s = wild(seed);
		s.battlers[1].species = 396;
		return s;
	};
	// The shakes after the choice and the four opening draws: the sixth draw on.
	auto shakesFrom = [](std::uint32_t seed, std::uint16_t below) {
		Lcg r{after(seed, 5)};
		int n = 0;
		while (n < 4 && r.next() < below)
			++n;
		return n;
	};
	int caught = 0, failed = 0;
	for (std::uint32_t k = 0; k < 64; ++k) {
		const std::uint32_t seed = 0x9E3779B9u * (k + 1);
		BattleState s = ready(seed);
		auto t = step(s, {.ball = pokeBall}, d);
		const int want = shakesFrom(seed, 0xC30B);
		PT_CHECK(t && t->thrown && t->thrown->shakes == want && t->thrown->caught == (want == 4) && s.caught == (want == 4));
		if (!t || !t->thrown)
			continue;
		if (want == 4) {
			++caught;
			PT_CHECK(s.over && t->actions.empty() && s.rng.state == after(seed, 9) && s.turns == 1);
			PT_CHECK(!step(s, {.ball = pokeBall}, d));
		} else {
			++failed;
			PT_CHECK(!s.over && t->actions.size() == 1 && t->actions[0].battler == 1 && s.turns == 1);
		}
	}
	PT_CHECK(caught > 0 && failed > 0);

	BattleState master = ready(before(0xFFFF0000, 6));  // its first shake fails
	auto t = step(master, {.ball = masterBall}, d);
	PT_CHECK(t && t->thrown && t->thrown->shakes == 0 && t->thrown->caught && master.caught && master.over);
	PT_CHECK(master.rng.state == 0xFFFF0000);
	auto loaded = load(save(master));
	PT_CHECK(loaded && *loaded == master);

	BattleState instant = ready(0x5EED);
	instant.battlers[1].hp = 1;
	t = step(instant, {.ball = ultraBall}, d);  // 244 × 2 = 488
	PT_CHECK(t && t->thrown && t->thrown->shakes == 4 && instant.caught && instant.rng.state == after(0x5EED, 5));

	BattleState trainer = ready(0x5EED);
	trainer.kind = Kind::Trainer;
	PT_CHECK(!step(trainer, {.ball = pokeBall}, d));
	BattleState both = ready(0x5EED);
	PT_CHECK(!step(both, {.run = true, .ball = pokeBall}, d));
	BattleState tie = ready(0x5EED);
	tie.battlers[0].speed = tie.battlers[1].speed;
	PT_CHECK(!step(tie, {.ball = pokeBall}, d));
	BattleState net = ready(0x5EED);
	PT_CHECK(!step(net, {.ball = 6}, d) && net == ready(0x5EED));
}

// An item on the fighter (battle.md, Healing items): healed at once within its maximum, then the four opening draws,
// a pair, the enemy's move and the closing pair (their draws: the replay of the game's turns); 0 for an item used on
// another member.
void healing() {
	const Data d = data();
	BattleState s = wild(0x5EED);
	s.battlers[0].hp = 10;
	auto t = step(s, {.heal = 20}, d);
	PT_CHECK(t && t->healed == 13 && t->actions.size() == 1 && t->actions[0].battler == 1 && s.turns == 1);
	PT_CHECK(t && s.battlers[0].hp == 23 - t->actions[0].damage);
	BattleState other = wild(0x5EED);
	t = step(other, {.heal = 0}, d);  // the fighter at full HP: the item went to another member
	PT_CHECK(t && t->healed == 0 && other.turns == 1);
	BattleState full = wild(0x5EED);
	PT_CHECK(!step(full, {.heal = 20}, d) && full == wild(0x5EED));
	BattleState both = wild(0x5EED);
	both.battlers[0].hp = 10;
	PT_CHECK(!step(both, {.ball = pokeBall, .heal = 20}, d));
	BattleState tie = wild(0x5EED);
	tie.battlers[0].hp = 10;
	tie.battlers[0].speed = tie.battlers[1].speed;
	PT_CHECK(!step(tie, {.heal = 20}, d));
	BattleState trainer = wild(0x5EED);  // items are played in trainer battles too
	trainer.kind = Kind::Trainer;
	trainer.battlers[0].hp = 10;
	PT_CHECK(step(trainer, {.heal = 20}, d).has_value());
}

// The shakes' distribution (rng): over 20000 seeds a Poké Ball at threshold 0xC30B should pass each shake with
// probability 0xC30B / 65536 and stop at the first failure. Pearson's chi-square over 0-4 shakes, 4 degrees of
// freedom, below 18.47 (p = 0.001).
void shakeDistribution() {
	Data d = data();
	d.species.resize(400);
	d.species[396].catchRate = 255;
	std::array<double, 5> seen{};
	constexpr int runs = 20000;
	for (std::uint32_t k = 0; k < runs; ++k) {
		BattleState s = wild(0x2545F491u * k + 0x6A09E667u);
		s.battlers[1].species = 396;
		auto t = step(s, {.ball = pokeBall}, d);
		PT_CHECK(t && t->thrown);
		if (t && t->thrown)
			seen[t->thrown->shakes] += 1;
	}
	const double p = 0xC30B / 65536.0;
	double chi = 0;
	for (int n = 0; n <= 4; ++n) {
		const double want = runs * (n < 4 ? std::pow(p, n) * (1 - p) : std::pow(p, 4));
		chi += (seen[std::size_t(n)] - want) * (seen[std::size_t(n)] - want) / want;
	}
	PT_CHECK(chi < 18.47);
	std::printf("battle_test: shakes over %d seeds: %.0f %.0f %.0f %.0f %.0f, chi-square %.2f\n", runs, seen[0], seen[1],
	            seen[2], seen[3], seen[4], chi);
}

// Experience from synthetic data (battle.md, Experience): yield × level / 7, × 3 / 2 for a trainer's, rounded down
// at each step; effort values within a total of 510; a level-up's stats, HP and moves.
void experience() {
	Data d = data();
	d.species.resize(3);
	d.learnsets.resize(3);
	d.species[1].baseStats = {50, 50, 50, 50, 50, 50};
	d.species[1].growthRate = 0;
	d.species[2].experienceYield = 65;
	d.species[2].effortYield = 2 << 6 | 1;  // speed 2, HP 1
	d.learnsets[1] = {{5, 10}, {7, 43}, {7, 45}};
	formats::ExperienceTable table{};
	for (std::size_t l = 2; l <= 100; ++l)
		table[l] = static_cast<std::uint32_t>(l * l * l);
	d.growth = {table};
	Battler me;
	me.species = 1;
	me.level = 4;
	me.experience = 64;
	me.moves = {33, 0, 0, 0};
	me.pp = {35, 0, 0, 0};
	me.personality = 0;  // nature 0: no change
	me.maxHp = me.hp = 20;
	Battler foe;
	foe.species = 2;
	foe.level = 3;
	Battler w = me;
	auto g = gain(w, foe, Kind::Wild, d);
	PT_CHECK(g && g->experience == 27 && g->levels == 0 && w.experience == 91 && w.level == 4 && w.hp == 20);
	PT_CHECK(w.effort == (std::array<std::uint8_t, 6>{1, 0, 0, 2, 0, 0}));
	Battler t = me;
	g = gain(t, foe, Kind::Trainer, d);
	PT_CHECK(g && g->experience == 40 && t.experience == 104);  // 27 × 3 / 2, not 65 × 3 × 1.5 / 7 = 41
	Battler traded = me;
	g = gain(traded, foe, Kind::Trainer, d, true);
	PT_CHECK(g && g->experience == 60);  // traded: 40 × 3 / 2
	// Up two levels: stats again at 6, HP up by the maximum's rise, 10 learnt at 5, 43 and 45 at 7 not reached.
	Battler up = me;
	up.hp = 7;
	foe.level = 20;
	g = gain(up, foe, Kind::Wild, d);
	Battler want = me;
	want.level = 6;
	want.effort = {1, 0, 0, 2, 0, 0};
	PT_CHECK(g && g->experience == 185 && g->levels == 2 && up.level == 6 && up.experience == 249);
	PT_CHECK(up.maxHp == (100 + 0) * 6 / 100 + 6 + 10 && up.attack == 100 * 6 / 100 + 5 && up.hp == 7 + up.maxHp - 20);
	PT_CHECK(g && g->learnt == std::vector<std::uint16_t>{10} && up.moves[1] == 10 && up.pp[1] == d.moves[10].pp);
	// A full move set keeps its four; the total of 510 effort values holds.
	Battler full = me;
	full.level = 6;
	full.experience = 300;
	full.moves = {33, 10, 52, 98};
	full.effort = {255, 254, 0, 0, 0, 0};
	foe.level = 30;
	g = gain(full, foe, Kind::Wild, d);
	PT_CHECK(g && full.level == 8 && g->learnt.empty() && full.moves == (std::array<std::uint16_t, 4>{33, 10, 52, 98}));
	PT_CHECK(full.effort == (std::array<std::uint8_t, 6>{255, 254, 0, 1, 0, 0}));
	foe.species = 9;
	PT_CHECK(!gain(full, foe, Kind::Wild, d));
}

// The game's experience (battle.md, Experience): the player's Turtwig of wild-jit.dst and battle-jit.dst, as the harness
// saw it after each win.
void gamesExperience() {
	const char *rom = std::getenv("PT_ROM");
	if (rom == nullptr)
		return;
	auto image = rom::Image::load(rom);
	auto d = image ? readData(*image) : Result<Data>(std::unexpected(image.error()));
	PT_CHECK(d.has_value());
	if (!d)
		return;
	auto turtwig = [&](std::uint32_t experience, std::uint8_t level, std::array<std::uint8_t, 6> effort) {
		Battler b;
		b.species = 387;
		b.level = level;
		b.ivs = 0x331CA991;
		b.personality = 0x8F5A81AF;
		b.experience = experience;
		b.effort = effort;
		b.moves = {33, 110, 0, 0};
		b.pp = {34, 40, 0, 0};
		return b;
	};
	auto foe = [](std::uint16_t species, std::uint8_t level) {
		Battler b;
		b.species = species;
		b.level = level;
		return b;
	};
	struct Case {
		Battler before, foe;
		Kind kind;
		bool traded;
		std::uint32_t experience;
		std::uint8_t level;
		std::array<std::uint16_t, 6> stats;  // HP, attack, defence, speed, special attack, special defence
		std::array<std::uint8_t, 6> effort;
		std::uint16_t hpBefore, hpAfter;
		std::uint16_t learnt;
	};
	const std::array<std::uint8_t, 6> speed1{0, 0, 0, 1, 0, 0}, speed2{0, 0, 0, 2, 0, 0}, many{100, 101, 102, 200, 104, 105};
	const std::vector<Case> cases{
		{turtwig(204, 6, speed1), foe(396, 3), Kind::Wild, false, 228, 6, {23, 14, 13, 9, 11, 13}, speed2, 23, 23, 0},
		{turtwig(204, 6, speed1), foe(396, 5), Kind::Wild, false, 244, 7, {25, 16, 14, 9, 12, 14}, speed2, 23, 25, 0},
		{turtwig(204, 6, speed1), foe(396, 10), Kind::Wild, false, 284, 7, {25, 16, 14, 9, 12, 14}, speed2, 10, 12, 0},
		{turtwig(200, 6, speed1), foe(396, 40), Kind::Wild, false, 520, 9, {30, 19, 17, 10, 14, 17}, speed2, 23, 30, 71},
		{turtwig(204, 6, many), foe(396, 10), Kind::Wild, false, 284, 7, {27, 18, 16, 12, 14, 16}, many, 23, 27, 0},
		{turtwig(135, 5, {}), foe(390, 5), Kind::Trainer, false, 204, 6, {23, 14, 13, 9, 11, 13}, speed1, 21, 23, 0},
		{turtwig(135, 5, {}), foe(390, 3), Kind::Trainer, false, 175, 5, {21, 13, 11, 8, 10, 11}, speed1, 21, 21, 0},
		{turtwig(135, 5, {}), foe(390, 6), Kind::Trainer, false, 217, 6, {23, 14, 13, 9, 11, 13}, speed1, 21, 23, 0},
		{turtwig(204, 6, speed1), foe(396, 3), Kind::Wild, true, 240, 7, {25, 16, 14, 9, 12, 14}, speed2, 23, 25, 0},
		{turtwig(204, 6, speed1), foe(396, 5), Kind::Wild, true, 264, 7, {25, 16, 14, 9, 12, 14}, speed2, 23, 25, 0},
		{turtwig(135, 5, {}), foe(390, 3), Kind::Trainer, true, 195, 6, {23, 14, 13, 9, 11, 13}, speed1, 21, 23, 0},
	};
	int same = 0;
	for (const Case &c : cases) {
		Battler b = c.before;
		b.maxHp = static_cast<std::uint16_t>(c.level == b.level ? c.stats[0] : (c.before.level == 5 ? 21 : 23));
		b.hp = c.hpBefore;
		auto g = gain(b, c.foe, c.kind, *d, c.traded);
		const bool ok = g && b.experience == c.experience && b.level == c.level && b.effort == c.effort &&
		                (b.level == c.before.level ||
		                 (b.maxHp == c.stats[0] && b.attack == c.stats[1] && b.defence == c.stats[2] &&
		                  b.speed == c.stats[3] && b.spAttack == c.stats[4] && b.spDefence == c.stats[5])) &&
		                b.hp == c.hpAfter && (c.learnt == 0 ? g->learnt.empty() : g->learnt == std::vector{c.learnt});
		same += ok;
		if (!ok)
			std::printf("battle_test: experience from %u to %u (game %u), level %u (game %u), hp %u (game %u)\n",
			            c.before.experience, b.experience, c.experience, b.level, c.level, b.hp, c.hpAfter);
	}
	PT_CHECK(same == static_cast<int>(cases.size()));
	std::printf("battle_test: the game's experience: %d of %zu wins the same\n", same, cases.size());
}

// The game's losses (battle.md, Losing): the money each cost in the harness, from the ROM's rates.
void gamesLosses() {
	const char *rom = std::getenv("PT_ROM");
	if (rom == nullptr)
		return;
	auto image = rom::Image::load(rom);
	auto d = image ? readData(*image) : Result<Data>(std::unexpected(image.error()));
	PT_CHECK(d.has_value());
	if (!d)
		return;
	PT_CHECK((d->lossRates == std::array<std::uint8_t, 9>{2, 4, 6, 9, 12, 16, 20, 25, 30}));
	auto at = [](std::uint8_t level) {
		Battler b;
		b.species = 387;
		b.level = level;
		return b;
	};
	struct Case {
		std::vector<Battler> party;
		std::uint8_t badges;
		std::uint32_t money, lost;
	};
	const std::vector<Case> cases{
		{{at(6)}, 0, 3500, 48},     {{at(20)}, 0, 3500, 160},  {{at(20)}, 0x03, 3500, 480},
		{{at(6)}, 0xFF, 3500, 720}, {{at(6)}, 0, 30, 30},      {{at(6), at(30)}, 0, 3500, 240},
	};
	for (const Case &c : cases)
		PT_CHECK(moneyLost(c.party, c.badges, c.money, *d) == c.lost);
	// The first rival battle (battle-jit.dst) paid 500: class 63's rate 25 × 4 × level 5.
	PT_CHECK(d->prizeRates.size() > 63 && d->prizeRates[63] == 25);
	int rivals = 0;
	for (std::uint16_t n = 1; n < d->trainers.size(); ++n) {
		const auto &party = d->parties[n];
		if (d->trainers[n].trainerClass == 63 && party.size() == 1 && party[0].species == 390 && party[0].level == 5) {
			++rivals;
			PT_CHECK(prize(n, *d) == 500u);
		}
	}
	PT_CHECK(rivals > 0);
	PT_CHECK(!prize(0, *d));
}

void wildBuild() {
	Data d = data();
	d.species.resize(3);
	d.learnsets.resize(3);
	d.species[2].baseStats = {40, 55, 30, 60, 30, 30};
	d.species[2].types = {0, 2};
	d.learnsets[2] = {{1, 33}, {1, 45}, {5, 10}, {7, 43}, {9, 52}, {9, 33}};
	for (std::uint32_t seed : {1u, 0x089A61E0u, 0xDEADBEEFu}) {
		Lcg field{seed};
		auto b = wildPokemon(field, 2, 9, d);
		PT_CHECK(b.has_value());
		if (!b)
			continue;
		// The same draws, by hand: nature, personality pairs until it has that nature, IVs, one more.
		Lcg r{seed};
		const std::uint32_t nature = r.next() / 0xA3Eu;
		std::uint32_t pid = 0;
		do {
			const std::uint32_t low = r.next();
			pid = low | std::uint32_t{r.next()} << 16;
		} while (pid % 25 != nature);
		const std::uint32_t ivs = (r.next() & 0x7FFFu) | (r.next() & 0x7FFFu) << 15;
		r.next();
		PT_CHECK(field == r && b->personality == pid && b->ivs == ivs);
		PT_CHECK(b->maxHp == (80 + (ivs & 31)) * 9 / 100 + 19 && b->hp == b->maxHp && b->types[1] == 2);
		// Moves 33, 45, 10, 43, 52 by level 9 (33 twice): the last four.
		PT_CHECK((b->moves == std::array<std::uint16_t, 4>{45, 10, 43, 52}) && b->pp[0] == 30);
	}
	Lcg field{1};
	PT_CHECK(!wildPokemon(field, 0, 5, d) && !wildPokemon(field, 2, 0, d) && !wildPokemon(field, 9, 5, d));
	{
		// Command 150's draws: the harness's seed 0x12345678 gave personality 0x84EA0B71 and IVs 0x3A70598A
		// (saves.md, A given Pokémon's entry), and the generator moved on four steps.
		Lcg given{0x12345678u};
		auto g = givenPokemon(given, 2, 9, d);
		Lcg four{0x12345678u};
		for (int i = 0; i < 4; ++i)
			four.next();
		PT_CHECK(g && g->personality == 0x84EA0B71u && g->ivs == 0x3A70598Au && given == four);
		PT_CHECK(g && (g->moves == std::array<std::uint16_t, 4>{45, 10, 43, 52}) && g->hp == g->maxHp);
		PT_CHECK(!givenPokemon(given, 0, 5, d) && !givenPokemon(given, 2, 0, d) && !givenPokemon(given, 9, 5, d));
	}
}

void saveAndLoad() {
	BattleState s = wild(0xDEADBEEF);
	s.battlers[1].personality = 0xB41DB491;
	s.battlers[1].ivs = 0x18A6CBD5;
	s.battlers[1].item = 0x1234;
	s.kind = Kind::Trainer;
	s.aiFlags = 0x23;
	s.criticals = false;
	s.turns = 3;
	s.battlers[0].stages[Attack] = 4;
	s.chant = {3, 0};
	auto bytes = save(s);
	auto back = load(bytes);
	PT_CHECK(back && *back == s);
	auto damaged = bytes;
	damaged[20] ^= 1;
	PT_CHECK(!load(damaged));
	PT_CHECK(!load(std::vector<std::uint8_t>(bytes.begin(), bytes.end() - 1)));
	auto other = bytes;
	other[4] ^= 0x40;
	PT_CHECK(!load(other));
	BattleState high = s;
	high.battlers[1].stages[Speed] = 13;
	PT_CHECK(!load(save(high)));
	BattleState chanted = s;
	chanted.chant[1] = 6;
	PT_CHECK(!load(save(chanted)));
	BattleState locked = s;
	locked.locked[0] = 3;
	PT_CHECK(!load(save(locked)));
	BattleState over = s;
	over.battlers[0].hp = over.battlers[0].maxHp + 1;
	PT_CHECK(!load(save(over)));
}

// PT_BATTLE_TURNS: lines from battle_turns.py. "case NAME KIND FLAGS CRITS SEED FORCED ACTION", two "battler" lines,
// then one "turn" line per turn the game played: the generator and both battlers after it, and who moved first (2: the
// player ran away). ACTION is "move" (slot 0), "run", "turn1" (a switch to the "member" line's Pokémon on the first turn,
// then slot 0), "faint" (slot 0, and the member sent in after the player's faints, before the next turn's line) or
// "enemy" (slot 0, and the trainer's member sent in after its first faints: the "member" line's, or with "reserve"
// lines, the one nextMember picks of those).
struct Recorded {
	std::string name;
	BattleState start;
	std::optional<std::uint8_t> forced;
	bool run = false;
	std::string action;
	std::optional<Battler> member;
	struct Reserve {
		std::uint16_t species;
		std::array<std::uint16_t, 4> moves;
		std::uint32_t personality;
	};
	std::vector<Reserve> reserves;
	struct After {
		std::uint32_t rng;
		std::array<Battler, 2> battlers;
		int first;
	};
	std::vector<After> turns;
};

bool readBattler(std::istringstream &in, Battler &b) {
	unsigned v[30];
	for (unsigned &x : v)
		if (!(in >> x))
			return false;
	b.species = std::uint16_t(v[0]);
	b.types = {std::uint8_t(v[1]), std::uint8_t(v[2])};
	b.level = std::uint8_t(v[3]);
	b.attack = std::uint16_t(v[4]);
	b.defence = std::uint16_t(v[5]);
	b.speed = std::uint16_t(v[6]);
	b.spAttack = std::uint16_t(v[7]);
	b.spDefence = std::uint16_t(v[8]);
	b.hp = std::uint16_t(v[9]);
	b.maxHp = std::uint16_t(v[10]);
	for (std::size_t i = 0; i < 4; ++i) {
		b.moves[i] = std::uint16_t(v[11 + i]);
		b.pp[i] = std::uint8_t(v[15 + i]);
	}
	for (std::size_t i = 0; i < 8; ++i)
		b.stages[i] = std::uint8_t(v[19 + i]);
	b.ability = std::uint8_t(v[27]);
	b.status = v[28];
	b.condition = v[29];
	return true;
}

std::vector<Recorded> readTurns(const char *path) {
	std::vector<Recorded> out;
	std::ifstream file(path);
	std::string line;
	while (std::getline(file, line)) {
		std::istringstream in(line);
		std::string word;
		in >> word;
		if (word == "case") {
			Recorded r;
			std::string kind, forced, action;
			unsigned flags = 0, crits = 0, seed = 0;
			in >> r.name >> kind >> std::hex >> flags >> std::dec >> crits >> std::hex >> seed >> std::dec >> forced >> action;
			r.run = action == "run";
			r.action = action;
			r.start.kind = kind == "trainer" ? Kind::Trainer : Kind::Wild;
			r.start.aiFlags = flags;
			r.start.criticals = crits != 0;
			r.start.rng.state = seed;
			if (forced != "-")
				r.forced = std::uint8_t(std::stoi(forced));
			out.push_back(r);
		} else if (word == "member" && !out.empty()) {
			Battler m;
			PT_CHECK(readBattler(in, m));
			out.back().member = m;
		} else if (word == "reserve" && !out.empty()) {
			unsigned species = 0, personality = 0;
			std::array<unsigned, 4> moves{};
			in >> species >> moves[0] >> moves[1] >> moves[2] >> moves[3] >> personality;
			out.back().reserves.push_back({std::uint16_t(species),
			                               {std::uint16_t(moves[0]), std::uint16_t(moves[1]), std::uint16_t(moves[2]),
			                                std::uint16_t(moves[3])},
			                               personality});
		} else if (word == "battler" && !out.empty()) {
			int i = 0;
			in >> i;
			PT_CHECK(readBattler(in, out.back().start.battlers[i & 1]));
		} else if (word == "turn" && !out.empty()) {
			Recorded::After a{};
			in >> std::hex >> a.rng >> std::dec >> a.first;
			PT_CHECK(readBattler(in, a.battlers[0]) && readBattler(in, a.battlers[1]));
			out.back().turns.push_back(a);
		}
	}
	return out;
}

void gamesTurns() {
	const char *rom = std::getenv("PT_ROM"), *turnsPath = std::getenv("PT_BATTLE_TURNS");
	if (rom == nullptr || turnsPath == nullptr)
		return;
	auto image = rom::Image::load(rom);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	auto d = readData(*image);
	PT_CHECK(d.has_value());
	if (!d)
		return;
	std::size_t played = 0, same = 0, refused = 0, criticals = 0, misses = 0, faints = 0, forcedAway = 0, runs = 0,
	            escapes = 0, switches = 0, sentIn = 0, switchedOut = 0, throws = 0, caught = 0, shakes = 0, heals = 0,
	            paralyses = 0, fullyParalysed = 0, confused = 0, hurt = 0, drains = 0, inflicted = 0, slept = 0, frozen = 0, flinches = 0, strikes = 0, recoils = 0, residuals = 0, squeezes = 0, drops = 0, bides = 0;
	for (const Recorded &r : readTurns(turnsPath)) {
		BattleState s = r.start;
		bool enemySent = false;  // the trainer has one more
		// Each reserve: the member's copy with its species, types and moves (battle_turns.py). The ability stays the
		// copied entry's, as the game's battler shows.
		std::vector<Battler> reserves;
		for (const Recorded::Reserve &v : r.reserves) {
			Battler b = *r.member;
			b.species = v.species;
			b.types = d->species[v.species].types;
			b.moves = v.moves;
			reserves.push_back(b);
		}
		if (r.action == "enemy" && r.member && reserves.empty())
			reserves.push_back(*r.member);
		s.reserves = static_cast<std::uint8_t>(reserves.size());
		for (std::size_t i = 0; i < reserves.size(); ++i) {
			s.reserve[i] = reserves[i];
			s.reserveMember[i] = static_cast<std::uint8_t>(i + 1);
		}
		for (std::size_t k = 0; k < r.turns.size(); ++k) {
			const auto &want = r.turns[k];
			std::optional<Battler> switchTo;
			if (r.action == "turn1" && k == 0)
				switchTo = r.member;
			std::optional<std::uint16_t> ball, heal;
			if (r.action.starts_with("ball"))
				ball = std::uint16_t(std::stoi(r.action.substr(4)));
			// A heal case uses its item whenever the fighter is hurt (battle_turns.py); the amounts are the items' (items.md).
			if (r.action.starts_with("heal") && s.battlers[0].hp < s.battlers[0].maxHp) {
				const std::map<int, std::uint16_t> amounts{{17, 20}, {26, 50}, {25, 200}, {24, 0xFFFF}, {23, 0xFFFF}};
				heal = amounts.at(std::stoi(r.action.substr(4)));
			}
			auto t = step(s,
			              {.player = {Choice{.slot = 0}}, .enemySlot = r.forced, .run = r.run, .switchTo = switchTo, .ball = ball,
			               .heal = heal},
			              *d);
			switches += switchTo.has_value();
			faints += t && s.over && !s.ran && !s.caught;
			if (t && r.action == "enemy" && r.member && !enemySent && s.over && s.battlers[1].hp == 0 && s.battlers[0].hp > 0) {
				enemySent = true;
				PT_CHECK(sendInNext(s, *d).has_value());
				++sentIn;
			}
			switchedOut += t && t->enemySwitched.has_value();
			if (t && r.action == "faint" && r.member && s.over && s.battlers[0].hp == 0 && s.battlers[1].hp > 0) {
				PT_CHECK(sendIn(s, *r.member).has_value());
				++sentIn;
			}
			++played;
			if (!t) {
				++refused;
				std::printf("battle_test: %s turn %zu refused: %s\n", r.name.c_str(), k + 1, t.error().message.c_str());
				break;
			}
			for (const Action &a : t->actions) {
				criticals += a.critical;
				misses += !a.hit;
				paralyses += a.paralysedTarget;
				confused += a.confusedTarget;
				drains += a.drained > 0;
				inflicted += a.statusTarget;
				drops += a.lowered;
				bides += a.move == 117 && a.damage > 0;
				strikes += a.strikes;
				recoils += a.recoiled > 0;
			}
			slept += std::size_t{t->slept[0]} + t->slept[1];
			frozen += std::size_t{t->frozen[0]} + t->frozen[1];
			flinches += std::size_t{t->flinched[0]} + t->flinched[1];
			residuals += std::size_t{t->residual[0] > 0} + (t->residual[1] > 0);
			squeezes += std::size_t{t->squeezed[0] > 0} + (t->squeezed[1] > 0);
			fullyParalysed += std::size_t{t->fullyParalysed[0]} + t->fullyParalysed[1];
			hurt += std::size_t{t->hurtItself[0]} + t->hurtItself[1];
			runs += r.run;
			escapes += s.ran;
			forcedAway += r.forced && *r.forced != t->enemyChoice;
			throws += t->thrown.has_value();
			heals += t->healed.has_value();
			caught += s.caught;
			if (t->thrown)
				shakes += t->thrown->shakes;
			// A battle that ends in a faint is compared without the generator (battle.md, Fainting).
			const int first = s.ran ? 2 : s.caught ? 3 : t->actions.empty() ? -1 : t->actions.front().battler;
			const bool ok = s.battlers[0] == want.battlers[0] && s.battlers[1] == want.battlers[1] && ((s.over && !s.ran && !s.caught) || s.rng.state == want.rng) &&
			                first == want.first;
			same += ok;
			if (!ok) {
				std::printf("battle_test: %s turn %zu differs: hp %u/%u vs %u/%u, rng %08x vs %08x, first %d vs %d\n",
				            r.name.c_str(), k + 1, s.battlers[0].hp, s.battlers[1].hp, want.battlers[0].hp,
				            want.battlers[1].hp, s.rng.state, want.rng, first, want.first);
				break;
			}
		}
	}
	PT_CHECK(played > 0 && same == played);
	std::printf("battle_test: the game's turns: %zu played, %zu the same, %zu refused; among them %zu critical hits, %zu "
	            "misses, %zu faints, %zu forced against the AI's choice, %zu runs, %zu escapes, %zu switches, %zu sent in "
	            "after a faint, %zu trainer switches out, %zu balls thrown, %zu shakes, %zu caught, %zu items used, %zu "
	            "paralysed, %zu fully paralysed, %zu confused, %zu hurt in confusion, %zu drains, %zu statuses given by a move, %zu turns asleep, %zu turns frozen, %zu flinch chances passed, %zu strikes of multi-hit moves, %zu recoils, %zu losses to poison or a burn, %zu to a hold, %zu stat drops by chance, %zu Bide releases\n",
	            played, same, refused, criticals, misses, faints, forcedAway, runs, escapes, switches, sentIn, switchedOut,
	            throws, shakes, caught, heals, paralyses, fullyParalysed, confused, hurt, drains, inflicted, slept, frozen, flinches, strikes, recoils, residuals, squeezes, drops, bides);
}

void gamesWild() {
	const char *rom = std::getenv("PT_ROM"), *path = std::getenv("PT_BATTLE_WILD");
	if (rom == nullptr || path == nullptr)
		return;
	auto image = rom::Image::load(rom);
	auto d = image ? readData(*image) : Result<Data>(std::unexpected(image.error()));
	PT_CHECK(d.has_value());
	if (!d)
		return;
	std::ifstream in(path);
	std::string line;
	int built = 0, same = 0;
	while (std::getline(in, line)) {
		std::istringstream words(line);
		std::string kind, seed, afterSlot, battleSeed, enemy;
		if (!(words >> kind >> seed >> afterSlot >> battleSeed >> enemy) || kind != "wild" || enemy.size() != 0x180)
			continue;
		std::vector<std::uint8_t> b(0xC0);
		for (std::size_t i = 0; i < b.size(); ++i)
			b[i] = static_cast<std::uint8_t>(std::stoul(enemy.substr(2 * i, 2), nullptr, 16));
		auto u16 = [&](std::size_t o) { return static_cast<std::uint16_t>(b[o] | b[o + 1] << 8); };
		auto u32 = [&](std::size_t o) { return static_cast<std::uint32_t>(u16(o) | std::uint32_t{u16(o + 2)} << 16); };
		std::uint32_t last = 0;  // the field generator after the draw returning to 0x02077F1F
		for (std::string draw; words >> draw;)
			if (draw.starts_with("02077f1f:"))
				last = static_cast<std::uint32_t>(std::stoul(draw.substr(9), nullptr, 16));
		Lcg field{static_cast<std::uint32_t>(std::stoul(afterSlot, nullptr, 16))};
		auto got = wildPokemon(field, u16(0), b[0x34], *d);
		++built;
		const bool ok = got && field.state == last && got->personality == u32(0x68) &&
		                got->ivs == (u32(0x14) & 0x3FFFFFFF) && got->maxHp == u16(0x50) && got->hp == u16(0x4C) &&
		                got->attack == u16(2) && got->defence == u16(4) && got->speed == u16(6) &&
		                got->spAttack == u16(8) && got->spDefence == u16(10) && got->types[0] == b[0x24] &&
		                got->types[1] == b[0x25] && got->ability == b[0x27] && [&] {
			                for (std::size_t i = 0; i < 4; ++i)
				                if (got->moves[i] != u16(0x0C + 2 * i) || got->pp[i] != b[0x2C + i])
					                return false;
			                return true;
		                }();
		same += ok;
		if (!ok)
			std::printf("battle_test: wild %s differs\n", seed.c_str());
	}
	PT_CHECK(built > 0 && same == built);
	std::printf("battle_test: the game's wild Pokémon: %d built, %d the same\n", built, same);
}

}  // namespace

// A trainer's party from synthetic data: the personality from the seeded generator's class-number-th draw and the
// class's gender, the IVs from the difficulty, the party's own moves, and refusals.
void trainerBuild() {
	Data d = data();
	d.species.resize(3);
	d.learnsets.resize(3);
	d.species[2].baseStats = {40, 55, 30, 60, 30, 30};
	d.learnsets[2] = {{1, 33}, {1, 45}, {5, 10}};
	d.trainers.resize(8);
	d.parties.resize(8);
	d.classGenders = {0, 0, 0, 1};
	d.trainers[7].trainerClass = 3;
	formats::trainer::Member m;
	m.difficulty = 100;
	m.level = 9;
	m.species = 2;
	d.parties[7] = {m, m};
	d.parties[7][1].moves = std::array<std::uint16_t, 4>{43, 0, 0, 0};
	auto party = trainerParty(7, d);
	PT_CHECK(party && party->size() == 2);
	if (!party || party->size() != 2)
		return;
	Lcg r{100 + 9 + 2 + 7};
	r.next();
	r.next();
	const std::uint32_t drawn = r.next();
	const std::uint32_t iv = 100 * 31 / 255;
	PT_CHECK((*party)[0].personality == (drawn << 8 | 0x78) && (*party)[0].ivs == (iv | iv << 5 | iv << 10 | iv << 15 |
	         iv << 20 | iv << 25));
	PT_CHECK(((*party)[0].moves == std::array<std::uint16_t, 4>{33, 45, 10, 0}) && (*party)[1].moves[0] == 43 &&
	         (*party)[1].moves[1] == 0 && (*party)[1].pp[0] == 30);
	d.classGenders[3] = 2;  // a pair class: as a male one
	auto paired = trainerParty(7, d);
	PT_CHECK(paired && ((*paired)[0].personality & 0xFF) == 0x88);
	PT_CHECK(!trainerParty(8, d) && !trainerParty(0, d));
	d.parties[7][0].item = 5;
	auto holding = trainerParty(7, d);
	PT_CHECK(holding && (*holding)[0].item == 5);
	BattleState held = wild(3);
	held.battlers[1].item = 5;
	PT_CHECK(!step(held, {}, d));
	d.parties[7][0].item = 0;
	d.parties[7][0].form = 1;
	PT_CHECK(!trainerParty(7, d));
	d.parties[7][0].form = 0;
	d.trainers[7].trainerClass = 4;
	PT_CHECK(!trainerParty(7, d));
}

void gamesTrainers() {
	const char *rom = std::getenv("PT_ROM"), *path = std::getenv("PT_BATTLE_TRAINER");
	if (rom == nullptr || path == nullptr)
		return;
	auto image = rom::Image::load(rom);
	auto d = image ? readData(*image) : Result<Data>(std::unexpected(image.error()));
	PT_CHECK(d.has_value());
	if (!d)
		return;
	std::ifstream in(path);
	std::string line;
	int built = 0, same = 0, refused = 0;
	while (std::getline(in, line)) {
		std::istringstream words(line);
		std::string kind;
		unsigned trainer = 0, v[17];
		std::string ivs, personality;
		if (!(words >> kind >> trainer) || kind != "trainer")
			continue;
		bool read = true;
		for (unsigned &x : v)
			read = read && static_cast<bool>(words >> x);
		if (!read || !(words >> ivs >> personality))
			continue;
		++built;
		auto party = trainerParty(static_cast<std::uint16_t>(trainer), *d);
		if (!party) {
			++refused;
			std::printf("battle_test: trainer %u refused: %s\n", trainer, party.error().message.c_str());
			continue;
		}
		const Battler &b = party->front();
		const std::array<unsigned, 17> got{b.species, b.level, b.attack, b.defence, b.speed, b.spAttack, b.spDefence,
		                                   b.hp, b.maxHp, b.moves[0], b.moves[1], b.moves[2], b.moves[3], b.pp[0],
		                                   b.pp[1], b.pp[2], b.pp[3]};
		bool ok = std::equal(got.begin(), got.end(), v) && b.ivs == std::stoul(ivs, nullptr, 16) &&
		          b.personality == std::stoul(personality, nullptr, 16);
		same += ok;
		if (!ok)
			std::printf("battle_test: trainer %u differs: species %u level %u attack %u personality %08x\n", trainer,
			            b.species, b.level, b.attack, b.personality);
	}
	PT_CHECK(built > 0 && same + refused == built && refused <= 2);
	std::printf("battle_test: the game's trainers: %d recorded, %d built the same, %d refused\n", built, same, refused);
}

// The trainer's next Pokémon (battle.md, The trainer's next Pokémon), with types numbered as the ROM's: 0 normal,
// 10 fire, 11 water, 12 grass.
void nextMembers() {
	Data d = data();
	d.types.rows.insert(d.types.rows.end(), {{10, 12, 20}, {12, 12, 5}, {11, 12, 5}, {12, 11, 20}, {10, 11, 5}});
	d.moves[111] = mv(0, 2, 0, 10, 100);  // a fire status move
	const auto member = [](std::uint8_t type, std::uint16_t move, std::uint16_t hp = 20) {
		Battler b;
		b.types = {type, type};
		b.moves = {move, 0, 0, 0};
		b.level = 50;
		b.attack = b.spAttack = b.defence = b.spDefence = 20;
		b.hp = b.maxHp = hp;
		return b;
	};
	Battler grass;
	grass.types = {12, 12};
	grass.defence = grass.spDefence = 20;
	Battler mixed = grass;
	mixed.types = {12, 11};
	Battler out = member(0, 10, 0);  // the fainted one, whose stats and types the estimate uses
	using V = std::vector<Battler>;
	// Phase 1: the fire member, scoring 160, has Ember, super effective.
	PT_CHECK(nextMember(V{member(0, 33), member(10, 52)}, out, grass, d) == 1u);
	// A status move counts by its type.
	PT_CHECK(nextMember(V{member(0, 33), member(10, 111)}, out, grass, d) == 1u);
	// Struck out with no super-effective move: phase 2, the most damage by the fainted one's stats, the earlier on a
	// tie.
	PT_CHECK(nextMember(V{member(10, 33), member(0, 10)}, out, grass, d) == 1u);
	PT_CHECK(nextMember(V{member(10, 10), member(0, 10)}, out, grass, d) == 0u);
	// ×2 then ×0.5 is not super effective; damage then picks Scratch, with the fainted one's same-type bonus, over
	// Ember's 40 × 1.
	PT_CHECK(nextMember(V{member(0, 10), member(10, 52)}, out, mixed, d) == 0u);
	// Fainted members are passed over; with no damaging move, the first that can fight.
	PT_CHECK(nextMember(V{member(10, 52, 0), member(0, 43), member(0, 45)}, out, grass, d) == 1u);
	PT_CHECK(!nextMember(V{member(0, 10, 0)}, out, grass, d));
	PT_CHECK(!nextMember(V{member(0, 500)}, out, grass, d));
}

// With PT_ROM: the cases of tools/harness/battle_next.py, whose answers the game gave. Only the reserves' types and
// moves count: the estimate takes the rest from the fainted battler.
void gamesNextMembers() {
	const char *rom = std::getenv("PT_ROM");
	if (rom == nullptr)
		return;
	auto image = rom::Image::load(rom);
	auto d = image ? readData(*image) : Result<Data>(std::unexpected(image.error()));
	PT_CHECK(d.has_value());
	if (!d)
		return;
	struct Case {
		std::vector<std::pair<std::uint16_t, std::array<std::uint16_t, 4>>> reserves;
		std::array<std::uint8_t, 2> opponent;
		std::uint16_t sent;
	};
	const std::array<std::uint8_t, 2> grass{12, 12}, ground{4, 4}, grassWater{12, 11};
	const Case cases[] = {
		{{{1, {10, 43}}, {4, {10, 43}}}, grass, 1},   {{{4, {10, 43}}, {1, {10, 43}}}, grass, 4},
		{{{1, {10, 43}}, {4, {52, 43}}}, grass, 4},   {{{4, {52, 43}}, {1, {10, 43}}}, grass, 4},
		{{{1, {52, 43}}, {4, {52, 43}}}, grass, 4},   {{{1, {52, 43}}, {4, {10, 43}}}, grass, 1},
		{{{1, {33}}, {4, {34}}}, grass, 4},           {{{1, {34}}, {4, {33}}}, grass, 1},
		{{{1, {43, 45}}, {4, {39}}}, grass, 1},       {{{1, {10, 43}}, {4, {33}}, {7, {34}}}, grass, 7},
		{{{19, {55}}, {170, {55}}}, ground, 19},      {{{170, {55}}, {19, {55}}}, ground, 170},
		{{{19, {33}}, {4, {241}}}, grass, 4},         {{{19, {34}}, {1, {52}}}, grassWater, 19},
		{{{19, {33}}, {1, {1}}}, grass, 1},           {{{1, {1}}, {19, {33}}}, grass, 1},
	};
	std::size_t same = 0;
	for (const Case &c : cases) {
		std::vector<Battler> party;
		for (const auto &[species, moves] : c.reserves) {
			Battler b;
			b.species = species;
			b.types = d->species[species].types;
			b.moves = moves;
			b.hp = b.maxHp = 19;
			party.push_back(b);
		}
		// The fainted Chimchar and the player's Turtwig as the battle's first turn left them: Turtwig's defence one
		// stage down from Leer (battle.md, The trainer's next Pokémon).
		Battler fainted;
		fainted.types = {10, 10};
		fainted.level = 2;
		fainted.attack = 9;
		fainted.spAttack = 10;
		Battler opponent;
		opponent.types = c.opponent;
		opponent.defence = 11;
		opponent.spDefence = 11;
		opponent.stages[Defence] = 5;
		auto pick = nextMember(party, fainted, opponent, *d);
		const bool ok = pick && party[*pick].species == c.sent;
		same += ok;
		if (!ok)
			std::printf("battle_test: next Pokémon: %u expected, %u picked\n", c.sent, pick ? party[*pick].species : 0u);
	}
	PT_CHECK(same == std::size(cases));
	std::printf("battle_test: the trainer's next Pokémon: %zu of %zu as the game picked\n", same, std::size(cases));
}

int main() {
	generator();
	nextMembers();
	switchOut();
	gamesNextMembers();
	damageAndStages();
	choices();
	turns();
	paralysis();
	confusion();
	drainHeal();
	sleepAndWave();
	burnAndPoison();
	wrapAndBind();
	freezing();
	dropsByChance();
	bideTurns3();
	calmMind();
	luckyChantTurns();
	lockOnTurns();
	running();
	catching();
	healing();
	shakeDistribution();
	experience();
	gamesExperience();
	gamesLosses();
	wildBuild();
	saveAndLoad();
	gamesTurns();
	trainerBuild();
	gamesWild();
	gamesTrainers();
	return test::finish("battle_test");
}
