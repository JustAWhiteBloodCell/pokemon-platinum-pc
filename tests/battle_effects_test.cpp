// Move effects and the before-move checks on synthetic moves (docs/re/battle.md): paralysis, confusion, drain,
// sleep, Thunder Wave, burn and poison, stat drops, Bide, Calm Mind, Lucky Chant, Lock-On, freeze, Wrap and Bind, Brave
// Bird, Close Combat, Double Hit, Foresight, Mean Look, Haze, Jump Kick and Pursuit.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "battle_fixture.h"
#include "rom/rom.h"
#include "rom_fixture.h"
#include "sim/battle/turn.h"
#include "sim/rng.h"

using namespace pt;
using namespace pt::test::battle;

namespace {

// Paralysis (battle.md, Paralysis): the chance draw after a hit, a quarter of the speed, and a draw before each move of
// a kParalysed battler that stops it one time in four, its PP kept.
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
		PT_CHECK(shock.paralysedTarget == chance && (s.battlers[1].status == kParalysed) == chance);
		// Paralysed by the hit, the Starly draws before its own move the same turn; stopped, one pair follows.
		const bool stoppedNow = t->fullyParalysed[1];
		PT_CHECK(t->actions.size() == (stoppedNow ? 1u : 2u) && (!stoppedNow || chance));
		const int enemyDraws = (chance ? 1 : 0) + (stoppedNow ? 2 : 3 + (t->actions[1].hit ? 4 : 2));
		PT_CHECK(s.rng.state == after(seed, 1 + 4 + 3 + (shock.hit ? 5 : 2) + enemyDraws + 2));
		stopped += stoppedNow;
		PT_CHECK(!stoppedNow || s.battlers[1].pp[0] == 35);
		paralysedSeeds += chance;
		// Next turn the kParalysed Starly is slower than the player still, and may be stopped.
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
	q.battlers[1].status = kParalysed;
	q.battlers[1].hp = q.battlers[1].maxHp = 999;
	auto qt = step(q, {}, d);
	PT_CHECK(qt && !qt->actions.empty() && qt->actions[0].battler == 0);
	Battler fast;
	fast.speed = 41;
	fast.status = kParalysed;
	PT_CHECK(orderSpeed(fast) == 10);
	// Refused: another status, a run with a status, paralysis through Limber.
	BattleState unplayed = wild(5);
	constexpr std::uint32_t kUnplayedStatus = 0x1000;  // past the bits the engine plays
	unplayed.battlers[1].status = kUnplayedStatus;
	PT_CHECK(!step(unplayed, {}, d));
	BattleState running = wild(5);
	running.battlers[0].status = kParalysed;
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
	kept.battlers[0].status = kParalysed;
	auto back = load(save(kept));
	PT_CHECK(back && back->battlers[0].status == kParalysed);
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
	// At 1 HP the self-hit knocks it out (battle.md, Confusion).
	int knockedOut = 0;
	for (std::uint32_t seed = 0; seed < 16; ++seed) {
		Battler w = weak;
		Lcg r{seed};
		auto in = hurtsItself(r, w, d.types);
		PT_CHECK(in.has_value());
		knockedOut += in && *in && w.hp == 0;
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
	// Refused: another condition bit, confused and kParalysed, a run while confused.
	BattleState other = wild(5);
	other.battlers[1].condition = 0x400;
	PT_CHECK(!step(other, {}, d));
	BattleState both = wild(5);
	both.battlers[1].condition = 3;
	both.battlers[1].status = kParalysed;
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
	formats::move::Move hypnosis{.effect = raw(Effect::PutToSleep), .kind = 2, .accuracy = 60};
	formats::move::Move wave{.effect = raw(Effect::Paralyse), .kind = 2, .type = 13, .accuracy = 100};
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
		para.status = kParalysed;
		auto failed = inflict(again, para, hypnosis, d.types);
		PT_CHECK(failed && !*failed && again.state == seed && para.status == kParalysed);
		Battler fresh;
		auto shocked = inflict(again, fresh, wave, d.types);
		PT_CHECK(shocked && *shocked && fresh.status == kParalysed && again.state == seed);
	}
	Battler insomniac;
	insomniac.ability = 15;
	Lcg r{1};
	PT_CHECK(!inflict(r, insomniac, hypnosis, d.types));
}

// Burn and poison (battle.md, Burn and poison): one draw for the chance, made for a fainted target too; no status on
// a battler that has one or whose type keeps it off; an eighth of the maximum HP at the turn's end, at least 1; a
// kBurned attacker's physical damage halved before the 2 is added.
void burnAndPoison() {
	const Data d = data();
	Move ember = mv(Effect::BurnChance, 1, 40, 10, 100);
	ember.effectChance = 10;
	Move sting = mv(Effect::PoisonChance, 0, 15, 3, 100);
	sting.effectChance = 30;
	int burns = 0;
	for (std::uint32_t seed = 0; seed < 200; ++seed) {
		Battler user, target;
		target.hp = target.maxHp = 40;
		Lcg r{seed};
		auto got = chanceToBurnOrPoison(r, user, target, ember);
		const bool expected = Lcg{seed}.next() % 100 < 10;
		PT_CHECK(got && *got == expected && r.state == after(seed, 1) && target.status == (expected ? kBurned : 0u));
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
	hurt.status = kPoisoned;
	PT_CHECK(residual(hurt) == 1);
	hurt.status = kBurned;
	hurt.maxHp = 80;
	PT_CHECK(residual(hurt) == 10);
	hurt.hp = 0;
	PT_CHECK(residual(hurt) == 0);
	Battler attacker = measured(), defender = measured();
	const Move tackle = mv(0, 0, 35, 0, 95);
	auto plain = damage(attacker, defender, tackle, d.types, false, 100);
	attacker.status = kBurned;
	auto halved = damage(attacker, defender, tackle, d.types, false, 100);
	const Move special = mv(0, 1, 40, 0, 100);
	auto unburnedSpecial = damage(measured(), defender, special, d.types, false, 100);
	auto burnedSpecial = damage(attacker, defender, special, d.types, false, 100);
	const std::uint64_t base = (50 * 2u / 5 + 2) * 35 * 137 / 91 / 50;
	PT_CHECK(plain && halved && *plain == base + 2 && *halved == base / 2 + 2);
	PT_CHECK(unburnedSpecial && burnedSpecial && *unburnedSpecial == *burnedSpecial);
	attacker.ability = 62;  // Guts
	PT_CHECK(!damage(attacker, defender, tackle, d.types, false, 100));
	// A double battle's spread move: 3/4 of the base, after the burn's half, before the 2 (battle-doubles.md,
	// Double battles).
	auto spread = damage(measured(), defender, tackle, d.types, false, 100, true);
	attacker.ability = 0;
	auto burnedSpread = damage(attacker, defender, tackle, d.types, false, 100, true);
	PT_CHECK(spread && *spread == base * 3 / 4 + 2 && burnedSpread && *burnedSpread == base / 2 * 3 / 4 + 2);
}

// Stat drops by chance (battle-moves.md, Stat drops by chance): one draw after a hit, below the chance lowers
// the effect's stage by 1; none at stage 0, on a fallen target, or Keen Eye's accuracy; Clear Body is
// refused.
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

// Bide (battle-moves.md, Bide): one PP, the lock and a counter of 2; the next turn stores; the third deals
// twice the damage taken since, and a full paralysis ends it.
void bideTurns3() {
	const Data d = data();
	for (std::uint32_t seed = 0; seed < 40; ++seed) {
		BattleState s = wild(seed);
		s.battlers[0].moves = {117, 33, 0, 0};
		s.battlers[0].hp = s.battlers[0].maxHp = 200;
		s.battlers[1].hp = s.battlers[1].maxHp = 200;
		auto t1 = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t1 && (s.battlers[0].condition & (kBideLock | kBideTurns)) == (kBideLock | 0x200) && s.battlers[0].pp[0] == 34);
		auto t2 = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t2 && (s.battlers[0].condition & kBideTurns) == 0x100 && s.battlers[0].pp[0] == 34);
		const std::uint16_t taken = static_cast<std::uint16_t>(200 - s.battlers[0].hp);
		auto t3 = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t3 && s.battlers[0].condition == 0 && t3->actions[0].battler == 0);
		PT_CHECK(t3 && t3->actions[0].damage == 2 * taken && s.battlers[1].hp == 200 - 2 * taken);
	}
	BattleState stopped = wild(3);
	stopped.battlers[0].moves = {117, 33, 0, 0};
	stopped.battlers[0].condition = kBideLock | 0x200;
	stopped.battlers[0].status = kParalysed;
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

// Lucky Chant (battle-moves.md, Lucky Chant): 5 turns on the user's side, counted down at each turn's end;
// used again while it lasts, it fails.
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

// Lock-On (battle-moves.md, Lock-On): the next turn the user's move hits whatever its accuracy draw; then it
// has ended.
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

// Brave Bird (battle-moves.md, Brave Bird): the user loses a third of the HP the target lost, at least 1,
// also when the target faints.
void braveBird() {
	const Data d = data();
	for (const std::uint16_t foeHp : {std::uint16_t{300}, std::uint16_t{6}}) {
		BattleState s = wild(3);
		s.battlers[0].moves = {116, 0, 0, 0};
		s.battlers[0].hp = s.battlers[0].maxHp = 300;
		s.battlers[1].hp = foeHp;
		auto t = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t.has_value());
		for (const Action &a : t ? t->actions : std::vector<Action>{})
			if (a.battler == 0 && a.hit)
				PT_CHECK(a.recoiled == std::max(1, a.damage / 3) && a.damage <= foeHp);
	}
}

// Close Combat (battle-moves.md, Close Combat): the user's defence and special defence one stage down, no
// draw; a stage at its floor stays.
void closeCombat() {
	const Data d = data();
	for (const auto &[def, want] : std::array<std::array<std::uint8_t, 2>, 2>{{{6, 5}, {0, 0}}}) {
		BattleState s = wild(4);
		s.battlers[0].moves = {118, 0, 0, 0};
		s.battlers[0].stages[Defence] = def;
		s.battlers[1].hp = s.battlers[1].maxHp = 300;
		auto t = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t && s.battlers[0].stages[Defence] == want && s.battlers[0].stages[SpDefence] == 5);
	}
}

// Double Hit (battle-moves.md, Double Hit): two strikes with no count draw; a knock-out at the first ends it.
void doubleHit() {
	const Data d = data();
	for (const auto &[foeHp, want] : std::array<std::array<std::uint16_t, 2>, 2>{{{300, 2}, {1, 1}}}) {
		BattleState s = wild(5);
		s.battlers[0].moves = {119, 0, 0, 0};
		s.battlers[1].hp = s.battlers[1].maxHp = foeHp;
		auto t = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t.has_value());
		for (const Action &a : t ? t->actions : std::vector<Action>{})
			if (a.battler == 0)
				PT_CHECK(a.hit && a.strikes == want);
	}
}

// Foresight (battle-moves.md, Foresight): no draw; once identified, a Ghost type takes a Normal move whose
// row follows the chart's mark.
void foresight() {
	Data d = data();
	d.types.split = 2;  // the Normal-against-Ghost row after the mark
	BattleState s = wild(6);
	s.battlers[0].moves = {120, 33, 0, 0};
	s.battlers[0].pp = {30, 30, 0, 0};
	s.battlers[1].types = {7, 7};
	s.battlers[1].hp = s.battlers[1].maxHp = 300;
	s.battlers[1].moves = {45, 0, 0, 0};
	PT_CHECK(step(s, {.player = {Choice{.slot = 0}}, .enemySlot = 0}, d) &&
	         (s.battlers[1].condition & kIdentified) != 0);
	int hits = 0;
	for (int i = 0; i < 5; ++i) {
		auto t = step(s, {.player = {Choice{.slot = 1}}, .enemySlot = 0}, d);
		PT_CHECK(t.has_value());
		for (const Action &a : t ? t->actions : std::vector<Action>{})
			hits += a.battler == 0 && a.damage > 0;
	}
	PT_CHECK(hits > 0 && s.battlers[1].hp < 300);
}

// Mean Look (battle-moves.md, Mean Look): the target is held; used again it fails; a held player's run takes
// no turn.
void meanLook() {
	const Data d = data();
	BattleState s = wild(7);
	s.battlers[1].moves = {121, 0, 0, 0};
	s.battlers[1].pp = {20, 0, 0, 0};
	s.battlers[0].hp = s.battlers[0].maxHp = 300;
	auto first = step(s, {.player = {Choice{.slot = 1}}, .enemySlot = 0}, d);
	PT_CHECK(first && (s.battlers[0].condition & kHeld) != 0);
	auto again = step(s, {.player = {Choice{.slot = 1}}, .enemySlot = 0}, d);
	bool failed = false;
	for (const Action &a : again ? again->actions : std::vector<Action>{})
		failed = failed || (a.battler == 1 && !a.hit);
	PT_CHECK(again && failed);
	const std::uint32_t turns = s.turns;
	const std::uint8_t pp = s.battlers[1].pp[0];
	auto run = step(s, {.run = true}, d);
	PT_CHECK(run && !s.ran && !s.over && s.turns == turns && s.battlers[1].pp[0] == pp);
}

// Future Sight (battle-moves.md, Future Sight): the random factor drawn at use, failing while one is due on
// the slot; the stored damage lands at the end of the turn two after, with one accuracy draw.
void futureSight() {
	const Data d = data();
	BattleState s = wild(9);
	s.battlers[0].moves = {125, 0, 0, 0};
	s.battlers[0].pp = {10, 0, 0, 0};
	s.battlers[1].hp = s.battlers[1].maxHp = 200;
	s.battlers[0].hp = s.battlers[0].maxHp = 200;
	auto used = step(s, {.enemySlot = 1}, d);
	PT_CHECK(used && s.foreseen[1] == kForeseeTurns - 1 && s.foreseenDamage[1] > 0 && s.foreseeing[1]);
	const std::uint16_t stored = s.foreseenDamage[1];
	auto again = step(s, {.enemySlot = 1}, d);
	bool failed = false;
	for (const Action &a : again ? again->actions : std::vector<Action>{})
		failed = failed || (a.battler == 0 && !a.hit);
	PT_CHECK(again && failed && s.foreseen[1] == 1 && s.foreseenDamage[1] == stored);
	const std::uint16_t before = s.battlers[1].hp;
	auto landed = step(s, {.enemySlot = 1}, d);
	PT_CHECK(landed && s.foreseen[1] == 0 && !s.foreseeing[1]);
	bool hit = false;
	for (const Action &a : landed ? landed->actions : std::vector<Action>{})
		hit = hit || (a.battler == 0 && a.target == 1 && a.damage == stored);
	PT_CHECK(hit == (s.battlers[1].hp == before - stored));
	const auto saved = load(save(s));
	PT_CHECK(saved && *saved == s);
}

// Imprison (battle-moves.md, Imprison): it marks the foe either way and works when the foe knows one of the
// user's moves; then the foe's choice, which would leave the shared move out, is refused.
void imprison() {
	const Data d = data();
	const auto usedBy = [](const Result<Turn> &t, std::uint8_t b) {
		for (const Action &a : t ? t->actions : std::vector<Action>{})
			if (a.battler == b)
				return a.hit;
		return false;
	};
	BattleState lone = wild(10);
	lone.battlers[0].moves = {126, 33, 0, 0};
	lone.battlers[0].pp = {10, 10, 0, 0};
	lone.battlers[1].moves = {45, 0, 0, 0};
	auto none = step(lone, {.enemySlot = 0}, d);
	PT_CHECK(none && !usedBy(none, 0) && lone.battlers[0].moveEffects == 0 &&
	         lone.battlers[1].moveEffects == kImprisonSeen);

	BattleState s = wild(11);
	s.battlers[0].moves = {126, 33, 0, 0};
	s.battlers[0].pp = {10, 10, 0, 0};
	s.battlers[1].moves = {33, 45, 0, 0};
	s.battlers[0].hp = s.battlers[0].maxHp = s.battlers[1].hp = s.battlers[1].maxHp = 200;
	auto used = step(s, {.enemySlot = 1}, d);
	PT_CHECK(used && usedBy(used, 0) && s.battlers[0].moveEffects == kImprisoning);
	const BattleState before = s;
	PT_CHECK(!step(s, {.enemySlot = 1}, d) && s == before);  // the wild foe's choice, with Tackle blocked
	const auto saved = load(save(s));
	PT_CHECK(saved && *saved == s);
}

// Magnet Rise (battle-moves.md, Magnet Rise): five turns out of a Ground move's reach, counted down at each
// turn's end; it fails while they run and with Levitate.
void magnetRise() {
	const Data d = data();
	BattleState s = wild(12);
	s.battlers[0].moves = {127, 0, 0, 0};
	s.battlers[0].pp = {10, 0, 0, 0};
	s.battlers[1].moves = {45, 0, 0, 0};
	Move ground = d.moves[33];
	ground.type = raw(Type::Ground);
	PT_CHECK(!untouched(ground, s.battlers[0], d.types));
	auto used = step(s, {.enemySlot = 0}, d);
	PT_CHECK(used && s.battlers[0].moveEffects == kMagnetRisen && s.battlers[0].counters == kRiseStart - kRiseTurn);
	PT_CHECK(untouched(ground, s.battlers[0], d.types) && !untouched(d.moves[33], s.battlers[0], d.types));
	for (int turn = 0; turn < 5; ++turn) {
		auto again = step(s, {.enemySlot = 0}, d);
		bool rose = false;
		for (const Action &a : again ? again->actions : std::vector<Action>{})
			rose = rose || (a.battler == 0 && a.hit);
		PT_CHECK(again && rose == (turn == 4));
	}
	PT_CHECK(s.battlers[0].counters == kRiseStart - kRiseTurn);  // worn off at the fifth turn's end, then used again
	const auto saved = load(save(s));
	PT_CHECK(saved && *saved == s);

	BattleState floating = wild(13);
	floating.battlers[0].moves = {127, 0, 0, 0};
	floating.battlers[0].pp = {10, 0, 0, 0};
	floating.battlers[0].ability = raw(Ability::Levitate);
	auto none = step(floating, {.enemySlot = 0}, d);
	PT_CHECK(none && floating.battlers[0].counters == 0);
}

// Gyro Ball (battle-moves.md, Gyro Ball): 25 times the target's compared speed over the user's, plus 1, at
// most 150; the turn's first sort stores the speeds before the move.
void gyroBall() {
	PT_CHECK(gyroPower(40, 120) == 76u && gyroPower(10, 100) == kGyroCap && gyroPower(120, 40) == 9u && !gyroPower(0, 40));
	const Data d = data();
	BattleState s = wild(14);
	s.battlers[0].moves = {128, 0, 0, 0};
	s.battlers[0].pp = {10, 0, 0, 0};
	s.battlers[1].moves = {45, 0, 0, 0};
	s.battlers[0].hp = s.battlers[0].maxHp = s.battlers[1].hp = s.battlers[1].maxHp = 300;
	s.battlers[0].speed = 10;
	s.battlers[1].speed = 40;
	auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && s.compared[0] == 10 && s.compared[1] == 40);
	std::uint16_t dealt = 0;
	for (const Action &a : t ? t->actions : std::vector<Action>{})
		dealt = a.battler == 0 && a.hit ? a.damage : dealt;
	PT_CHECK(dealt > 0);
	const auto saved = load(save(s));
	PT_CHECK(saved && *saved == s);
}

// Captivate (battle-moves.md, Captivate): special attack two stages down at a foe of the other gender; it
// fails at the same gender and at a genderless one. Genders from the species' ratio and the personality's low
// byte.
void captivate() {
	Data d = data();
	d.species.resize(3);
	d.species[1].genderRatio = 127;
	d.species[2].genderRatio = formats::kNoGender;
	const auto after = [&](std::uint16_t foeSpecies, std::uint32_t foePersonality) {
		BattleState s = wild(15);
		s.battlers[0].species = 1;
		s.battlers[0].personality = 0x10;  // female
		s.battlers[0].moves = {129, 0, 0, 0};
		s.battlers[0].pp = {10, 0, 0, 0};
		s.battlers[1].species = foeSpecies;
		s.battlers[1].personality = foePersonality;
		s.battlers[1].moves = {45, 0, 0, 0};
		auto t = step(s, {.enemySlot = 0}, d);
		return t ? s.battlers[1].stages[SpAttack] : std::uint8_t{0xFF};
	};
	PT_CHECK(after(1, 0x80) == kNeutralStage - 2);  // a male foe
	PT_CHECK(after(1, 0x20) == kNeutralStage);      // a female foe
	PT_CHECK(after(2, 0x80) == kNeutralStage);      // a genderless foe
}

// Haze (battle-moves.md, Haze): every battler's stages back to neutral, no draw.
void haze() {
	const Data d = data();
	BattleState s = wild(8);
	s.battlers[0].moves = {122, 0, 0, 0};
	s.battlers[0].stages[Attack] = 9;
	s.battlers[1].stages[Evasion] = 3;
	s.battlers[1].moves = {110, 0, 0, 0};  // Withdraw raises its defence after the Haze
	s.battlers[0].speed = 30;
	auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && s.battlers[0].stages[Attack] == kNeutralStage && s.battlers[1].stages[Evasion] == kNeutralStage);
}

// Jump Kick (battle-moves.md, Jump Kick): on a miss the user loses half the would-be damage, at most half the
// target's maximum HP.
void jumpKick() {
	const Data d = data();
	BattleState s = wild(9);
	s.battlers[0].moves = {123, 0, 0, 0};
	s.battlers[0].hp = s.battlers[0].maxHp = 300;
	s.battlers[1].moves = {45, 0, 0, 0};
	auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t.has_value());
	for (const Action &a : t ? t->actions : std::vector<Action>{})
		if (a.battler == 0)
			PT_CHECK(!a.hit && a.recoiled > 0 && a.recoiled <= s.battlers[1].maxHp / 2 &&
			         s.battlers[0].hp == 300 - a.recoiled);
}

// Pursuit (battle-moves.md, Pursuit): at the player's switch the enemy's Pursuit hits the battler leaving,
// its PP spent, and the enemy does not act again: the newcomer is untouched.
void pursuit() {
	const Data d = data();
	BattleState s = wild(10);
	s.battlers[1].moves = {124, 124, 0, 0};
	s.battlers[1].pp = {20, 20, 0, 0};
	Battler newcomer = s.battlers[0];
	newcomer.species = 1;
	auto t = step(s, {.enemySlot = 1, .switchTo = newcomer}, d);
	PT_CHECK(t && s.battlers[0].hp == newcomer.hp && s.battlers[1].pp[0] == 19 && s.battlers[1].pp[1] == 20);
	PT_CHECK(t && t->actions.size() == 1 && t->actions[0].battler == 1 && t->actions[0].damage > 0);
}

// Level damage at a type it cannot touch (battle.md, Fixed damage): the accuracy draw, then no effect.
void levelDamageUntouched() {
	Data d = data();
	d.moves[125] = mv(Effect::LevelDamage, 1, 1, 7, 100);  // not the ROM's number: Night Shade, Ghost
	d.types.rows.push_back({7, 0, 0});                       // Ghost does not touch Normal
	BattleState s = wild(11);
	s.battlers[0].moves = {125, 0, 0, 0};
	s.battlers[0].pp = {15, 0, 0, 0};
	s.battlers[1].types = {0, 0};
	s.battlers[1].moves = {45, 0, 0, 0};
	const std::uint16_t hp = s.battlers[1].hp;
	auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && s.battlers[1].hp == hp);
}

// Focus Energy (battle-moves.md, Focus Energy): no draw; it sets the user's focus bit and fails when the bit
// is set.
void focusEnergy() {
	Data d = data();
	d.moves[130] = mv(Effect::FocusEnergy, 2, 0, 0, 0);  // not the ROM's number
	d.moves[130].target = raw(Target::User);
	BattleState s = wild(12);
	s.battlers[0].moves = {130, 0, 0, 0};
	s.battlers[0].pp = {30, 0, 0, 0};
	s.battlers[1].moves = {45, 0, 0, 0};
	auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && (s.battlers[0].condition & kFocused) != 0);
	t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && (s.battlers[0].condition & kFocused) != 0 && s.battlers[0].pp[0] == 28);
}

// Poison Gas (battle-moves.md, Poison Gas): poisons a target with no status, and not one with a status
// already. At a Poison or Steel type, or at Immunity, it is refused.
void poisonGas() {
	Data d = data();
	d.moves[131] = mv(Effect::Poison, 2, 0, raw(Type::Poison), 100);  // not the ROM's number
	const auto after = [&](std::uint8_t type, std::uint8_t ability, std::uint8_t status) {
		BattleState s = wild(13);
		s.battlers[0].moves = {131, 0, 0, 0};
		s.battlers[0].pp = {40, 0, 0, 0};
		s.battlers[1].types = {type, type};
		s.battlers[1].ability = ability;
		s.battlers[1].status = status;
		s.battlers[1].moves = {45, 0, 0, 0};
		auto t = step(s, {.enemySlot = 0}, d);
		return t ? s.battlers[1].status : std::uint8_t{0xFF};
	};
	PT_CHECK(after(raw(Type::Normal), 0, 0) == kPoisoned);
	PT_CHECK(after(raw(Type::Poison), 0, 0) == 0xFF);
	PT_CHECK(after(raw(Type::Steel), 0, 0) == 0xFF);
	PT_CHECK(after(raw(Type::Normal), raw(Ability::Immunity), 0) == 0xFF);
	PT_CHECK(after(raw(Type::Normal), 0, kBurned) == kBurned);
}

// Fake Out (battle-moves.md, Fake Out): it hits on its user's first turn; later its failure is refused, not
// played.
void fakeOut() {
	Data d = data();
	d.moves[132] = mv(Effect::FakeOut, 0, 40, 0, 100, 1);  // not the ROM's number
	BattleState s = wild(14);
	s.battlers[0].moves = {132, 0, 0, 0};
	s.battlers[0].pp = {10, 0, 0, 0};
	s.battlers[0].hp = s.battlers[0].maxHp = 300;
	s.battlers[1].hp = s.battlers[1].maxHp = 300;
	s.battlers[1].moves = {45, 0, 0, 0};
	auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && s.battlers[1].hp < 300);
	PT_CHECK(!step(s, {.enemySlot = 0}, d));
}

// Mud Sport (battle-moves.md, Mud Sport): no draw; it marks its user and fails while the mark is there. With
// the mark on any battler an Electric move's power is halved.
void mudSport() {
	Data d = data();
	d.moves[133] = mv(Effect::MudSport, 2, 0, raw(Type::Ground), 0);  // not the ROM's number
	d.moves[133].target = raw(Target::Field);
	d.moves[134] = mv(Effect::PlainDamage, 1, 40, raw(Type::Electric), 100);  // not the ROM's number: as ThunderShock
	BattleState s = wild(16);
	s.battlers[0].moves = {133, 0, 0, 0};
	s.battlers[0].pp = {15, 0, 0, 0};
	s.battlers[1].moves = {45, 0, 0, 0};
	auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && (s.battlers[0].moveEffects & kMudSport) != 0);
	t = step(s, {.enemySlot = 0}, d);
	bool failed = false;
	for (const Action &a : t ? t->actions : std::vector<Action>{})
		failed = failed || (a.battler == 0 && !a.hit);
	PT_CHECK(t && failed);
	const auto struck = [&](bool marked) {
		BattleState e = wild(17);
		e.battlers[1].hp = e.battlers[1].maxHp = 300;
		e.battlers[0].moves = {134, 0, 0, 0};
		e.battlers[0].pp = {30, 0, 0, 0};
		e.battlers[1].moves = {45, 0, 0, 0};
		e.battlers[1].moveEffects = marked ? kMudSport : 0;  // on the foe: any battler's mark counts
		auto r = step(e, {.enemySlot = 0}, d);
		return r ? 300 - e.battlers[1].hp : -1;
	};
	PT_CHECK(struck(true) > 0 && struck(true) < struck(false));
	PT_CHECK(sported(d.moves[134], kMudSport).power == 20 && sported(d.moves[134], 0).power == 40 &&
	         sported(d.moves[33], kMudSport).power == d.moves[33].power);
	// Water Sport (battle-moves.md, Water Sport): the same with its own mark, for Fire moves; each Sport
	// halves its type once.
	d.moves[136] = mv(Effect::WaterSport, 2, 0, raw(Type::Water), 0);  // not the ROM's number
	d.moves[136].target = raw(Target::Field);
	d.moves[137] = mv(Effect::PlainDamage, 1, 41, raw(Type::Fire), 100);  // not the ROM's number: an odd power
	BattleState w = wild(16);
	w.battlers[0].moves = {136, 0, 0, 0};
	w.battlers[0].pp = {15, 0, 0, 0};
	w.battlers[1].moves = {45, 0, 0, 0};
	PT_CHECK(step(w, {.enemySlot = 0}, d) && (w.battlers[0].moveEffects & kWaterSport) != 0);
	PT_CHECK(sported(d.moves[137], kWaterSport).power == 20 && sported(d.moves[137], kMudSport).power == 41 &&
	         sported(d.moves[137], kMudSport | kWaterSport).power == 20 &&
	         sported(d.moves[134], kWaterSport).power == 40);
}

// AncientPower (battle-moves.md, AncientPower): after the hit, the chance's draw; when it passes, each of the
// user's five stats one stage up, one at the top left there.
void ancientPower() {
	Data d = data();
	d.moves[135] = mv(Effect::RaiseAllChance, 1, 60, raw(Type::Rock), 100);  // not the ROM's number
	d.moves[135].effectChance = 100;  // not the ROM's chance: every hit raises
	BattleState s = wild(18);
	s.battlers[0].moves = {135, 0, 0, 0};
	s.battlers[0].pp = {5, 0, 0, 0};
	s.battlers[0].stages[Speed] = kMaxStage;
	s.battlers[1].hp = s.battlers[1].maxHp = 300;
	s.battlers[1].moves = {45, 0, 0, 0};
	auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && s.battlers[1].hp < 300);
	PT_CHECK(s.battlers[0].stages[Defence] == kNeutralStage + 1 && s.battlers[0].stages[SpDefence] == kNeutralStage + 1);
	PT_CHECK(s.battlers[0].stages[Speed] == kMaxStage);
	bool raised = false;
	for (const Action &a : t ? t->actions : std::vector<Action>{})
		raised = raised || (a.battler == 0 && a.raisedSelf);
	PT_CHECK(raised);

	// Metal Claw (battle-moves.md, Metal Claw): the same chance, the attack alone.
	d.moves[135].effect = raw(Effect::RaiseAttackChance);
	BattleState claw = wild(18);
	claw.battlers[0].moves = {135, 0, 0, 0};
	claw.battlers[0].pp = {5, 0, 0, 0};
	claw.battlers[1].hp = claw.battlers[1].maxHp = 300;
	claw.battlers[1].moves = {33, 0, 0, 0};
	t = step(claw, {.enemySlot = 0}, d);
	PT_CHECK(t && claw.battlers[0].stages[Attack] == kNeutralStage + 1 &&
	         claw.battlers[0].stages[Defence] == kNeutralStage);
}

// Aqua Ring (battle-moves.md, Aqua Ring): no draw; it marks its user and fails while the mark is there. A
// marked battler gets a sixteenth of its maximum HP back at the turn's end, at most what it lacks.
void aquaRing() {
	Data d = data();
	d.moves[136] = mv(Effect::AquaRing, 2, 0, raw(Type::Water), 0);  // not the ROM's number
	d.moves[136].target = raw(Target::User);
	BattleState s = wild(19);
	s.battlers[0].moves = {136, 0, 0, 0};
	s.battlers[0].pp = {20, 0, 0, 0};
	s.battlers[0].maxHp = 160;
	s.battlers[0].hp = 100;
	s.battlers[1].moves = {45, 0, 0, 0};
	auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && (s.battlers[0].moveEffects & kAquaRing) != 0);
	PT_CHECK(t && t->ringed[0] == 10 && s.battlers[0].hp == 110);
	s.battlers[0].hp = 155;
	t = step(s, {.enemySlot = 0}, d);
	bool failed = false;
	for (const Action &a : t ? t->actions : std::vector<Action>{})
		failed = failed || (a.battler == 0 && !a.hit);
	PT_CHECK(t && failed && t->ringed[0] == 5 && s.battlers[0].hp == 160);
}

// Minimize (battle-moves.md, Minimize): evasion one stage up, with no draw, and the user marked even when the
// stage is at the top already.
void minimize() {
	Data d = data();
	d.moves[137] = mv(Effect::Minimize, 2, 0, 0, 0);  // not the ROM's number
	d.moves[137].target = raw(Target::User);
	BattleState s = wild(20);
	s.battlers[0].moves = {137, 0, 0, 0};
	s.battlers[0].pp = {20, 0, 0, 0};
	s.battlers[1].moves = {45, 0, 0, 0};
	auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && s.battlers[0].stages[Evasion] == kNeutralStage + 1 && (s.battlers[0].moveEffects & kMinimized) != 0);
	s.battlers[0].stages[Evasion] = kMaxStage;
	s.battlers[0].moveEffects = 0;
	t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && s.battlers[0].stages[Evasion] == kMaxStage && (s.battlers[0].moveEffects & kMinimized) != 0);
}

// Roar (battle-moves.md, Roar and Whirlwind) in a single battle: at a wild Pokémon, or by one, it ends the
// battle as a run; at a trainer's it brings in the reserve, the one that went out among the reserves again.
void roar() {
	Data d = data();
	constexpr std::uint16_t kRoarMove = 136;  // not the ROM's number
	d.moves[kRoarMove] = mv(Effect::Roar, 2, 0, 0, 100, -6);
	BattleState s = wild(30);
	s.battlers[0].moves = {kRoarMove, 0, 0, 0};
	s.battlers[0].pp = {20, 0, 0, 0};
	BattleState trainer = s;
	auto t = step(s, {.enemySlot = 1}, d);
	PT_CHECK(t && s.over && s.ran);
	// The wild Pokémon's own Roar ends it too; at a level above the player's it draws no level test.
	BattleState roared = wild(30);
	roared.battlers[1].moves = {kRoarMove, 0, 0, 0};
	roared.battlers[1].level = 60;
	t = step(roared, {.enemySlot = 0}, d);
	PT_CHECK(t && roared.over && roared.ran && t->actions.back().battler == 1);
	trainer.kind = Kind::Trainer;
	const Battler lead = trainer.battlers[1];
	trainer.reserve[0] = lead;
	trainer.reserve[0].species = 16;
	trainer.reserveMember[0] = 1;
	trainer.reserves = 1;
	trainer.enemyParty = 2;
	t = step(trainer, {.enemySlot = 1}, d);
	PT_CHECK(t && t->forcedIn == 1 && trainer.battlers[1].species == 16 && trainer.enemyMember == 1);
	PT_CHECK(trainer.reserves == 1 && trainer.reserve[0].species == lead.species && trainer.reserveMember[0] == 0);
	BattleState rocky = trainer;
	rocky.rocks[1] = true;
	PT_CHECK(!step(rocky, {.enemySlot = 1}, d));
}

// Baton Pass (battle-moves.md, Baton Pass) in a single battle, by a trainer's Pokémon: the reserve comes in
// with its stages and Focus Energy, and the one that went out waits among the reserves with neither; with no
// reserve it fails and nothing changes.
void batonPass() {
	Data d = data();
	constexpr std::uint16_t kBatonMove = 137;  // not the ROM's number
	d.moves[kBatonMove] = mv(Effect::BatonPass, 2, 0, 0, 0);
	d.moves[kBatonMove].target = raw(Target::User);
	BattleState s = wild(31);
	s.kind = Kind::Trainer;
	s.battlers[1].moves = {kBatonMove, 0, 0, 0};
	s.battlers[1].pp = {20, 0, 0, 0};
	s.battlers[1].stages[Attack] = kNeutralStage + 2;
	s.battlers[1].condition = kFocused;
	const Battler lead = s.battlers[1];
	BattleState alone = s;
	s.reserve[0] = lead;
	s.reserve[0].species = 16;
	s.reserve[0].stages.fill(kNeutralStage);
	s.reserve[0].condition = 0;
	s.reserveMember[0] = 1;
	s.reserves = 1;
	s.enemyParty = 2;
	auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && t->forcedIn == 1 && s.battlers[1].species == 16 && s.enemyMember == 1);
	PT_CHECK(s.battlers[1].stages[Attack] == kNeutralStage + 2 && s.battlers[1].condition == kFocused);
	PT_CHECK(s.reserve[0].species == lead.species && s.reserve[0].stages[Attack] == kNeutralStage &&
	         s.reserve[0].condition == 0);
	t = step(alone, {.enemySlot = 0}, d);
	PT_CHECK(t && !t->forcedIn && alone.battlers[1].species == lead.species &&
	         alone.battlers[1].stages[Attack] == kNeutralStage + 2);
	// The player's, to the member of the party place it chose; with none chosen it is refused.
	BattleState mine = wild(32);
	mine.kind = Kind::Trainer;
	mine.battlers[0].moves = {kBatonMove, 0, 0, 0};
	mine.battlers[0].pp = {20, 0, 0, 0};
	mine.battlers[0].stages[Defence] = kNeutralStage - 2;
	mine.playerBench[0] = mine.battlers[0];
	mine.playerBench[0].species = 390;
	mine.playerBench[0].stages.fill(kNeutralStage);
	mine.playerBenchMember[0] = 2;
	mine.playerReserves = 1;
	mine.playerParty = 3;
	BattleState unchosen = mine;
	PT_CHECK(!step(unchosen, {.player = {Choice{.slot = 0}}}, d));
	t = step(mine, {.player = {Choice{.slot = 0, .passTo = 2}}}, d);
	PT_CHECK(t && t->playerForcedIn == 2 && mine.battlers[0].species == 390 && mine.playerMember == 2);
	PT_CHECK(mine.battlers[0].stages[Defence] == kNeutralStage - 2 && mine.playerBenchMember[0] == 0);
}

// Wake-Up Slap (battle-moves.md, Wake-Up Slap): double power at a sleeping target, which it wakes if it
// stands.
void wakeUpSlap() {
	Data d = data();
	d.moves[138] = mv(Effect::WakeUpSlap, 0, 60, raw(Type::Fighting), 100);  // not the ROM's number
	const auto struck = [&](bool asleep) {
		BattleState e = wild(21);
		e.battlers[1].hp = e.battlers[1].maxHp = 300;
		e.battlers[0].moves = {138, 0, 0, 0};
		e.battlers[0].pp = {10, 0, 0, 0};
		e.battlers[1].moves = {45, 0, 0, 0};
		e.battlers[1].status = asleep ? 3 : 0;
		auto r = step(e, {.enemySlot = 0}, d);
		PT_CHECK(r && (e.battlers[1].status & kSleepTurns) == 0);
		return r ? 300 - e.battlers[1].hp : -1;
	};
	PT_CHECK(struck(false) > 0 && struck(true) > struck(false));
}

// Metronome (battle-moves.md, Metronome): refused in a single battle, where its foe draw is not measured. Its
// list reads to the end mark, skipping the gap mark, and refuses a list with no end. The doubles test plays
// the call.
void metronome() {
	Data d = data();
	constexpr std::uint8_t kNoType = 0;
	constexpr std::uint8_t kNoAccuracyCheck = 0;
	d.moves[139] = mv(Effect::Metronome, raw(MoveKind::Status), 0, kNoType, kNoAccuracyCheck);  // not the ROM's number
	d.moves[139].target = raw(Target::Varies);
	BattleState s = wild(22);
	s.battlers[0].moves = {139, 0, 0, 0};
	s.battlers[0].pp = {10, 0, 0, 0};
	PT_CHECK(!step(s, {.enemySlot = 0}, d));

	const std::vector<std::uint8_t> list{118, 0, 0xFE, 0xFF, 214, 0, 0xFF, 0xFF};
	auto read = readUncallable(list, 0);
	PT_CHECK(read && (*read == std::vector<std::uint16_t>{118, 214}));
	PT_CHECK(!readUncallable(std::vector<std::uint8_t>{118, 0, 214}, 0));       // truncated
	PT_CHECK(!readUncallable(std::vector<std::uint8_t>(2 * kUncallableMost + 4, 1), 0));  // no end mark
	PT_CHECK(!readUncallable(list, list.size()));                                  // past the end
}

// Freeze (battle.md, Freeze): one draw at the frozen battler's move, r % 5 == 0 thaws; Flame Wheel thaws it whatever
// the draw. Ice Fang's chance draws before the target's HP, status and type are read.
void freezing() {
	const Move plain{.effect = 0, .kind = 0, .power = 40}, wheel{.effect = raw(Effect::BurnAndThaw), .kind = 0, .power = 60};
	const Move fang{.effect = raw(Effect::IceFang), .kind = 0, .power = 65, .type = 15, .effectChance = 10};
	int thawed = 0;
	for (std::uint32_t seed = 0; seed < 64; ++seed) {
		Battler b;
		b.status = kFreezeBit;
		Lcg r{seed};
		const bool stays = staysFrozen(r, b, plain);
		PT_CHECK(r.state == after(seed, 1) && stays == (Lcg{seed}.next() % 5 != 0) && ((b.status & kFreezeBit) != 0) == stays);
		thawed += !stays;
		Battler w;
		w.status = kFreezeBit;
		Lcg rw{seed};
		PT_CHECK(!staysFrozen(rw, w, wheel) && rw.state == after(seed, 1) && w.status == 0);
		Battler awake;
		Lcg none{seed};
		PT_CHECK(!staysFrozen(none, awake, plain) && none.state == seed);

		Battler user, target, ice, down, burnt;
		target.hp = ice.hp = burnt.hp = 10;
		ice.types = {15, 15};
		burnt.status = kBurned;
		const bool chance = Lcg{seed}.next() % 100 < 10;
		for (Battler *t : {&target, &ice, &down, &burnt}) {
			Lcg rf{seed};
			auto frozen = chanceToFreeze(rf, user, *t, fang);
			PT_CHECK(frozen && rf.state == after(seed, 1) && *frozen == (chance && t == &target));
		}
		PT_CHECK(((target.status & kFreezeBit) != 0) == chance && ice.status == 0 && burnt.status == kBurned);
	}
	PT_CHECK(thawed > 0 && thawed < 64);
}

// Wrap and Bind (battle-moves.md, Wrap and Bind): one draw, r % 4 + 3, into the condition's bits 13-15, none
// for a target already held or down; at each turn end the counter falls and, while not 0, a sixteenth of the
// maximum HP is lost.
void wrapAndBind() {
	for (std::uint32_t seed = 0; seed < 64; ++seed) {
		Battler b;
		b.hp = b.maxHp = 15;
		Lcg r{seed};
		hold(r, b);
		const std::uint32_t turns = (b.condition & kTrapTurns) >> 13;
		PT_CHECK(r.state == after(seed, 1) && turns == Lcg{seed}.next() % 4u + 3u);
		hold(r, b);
		PT_CHECK(r.state == after(seed, 1) && (b.condition & kTrapTurns) >> 13 == turns);
		int losses = 0;
		for (std::uint32_t end = 1; end <= turns; ++end) {
			auto lost = squeeze(b);
			PT_CHECK(lost.has_value());
			if (lost && *lost > 0) {
				++losses;
				PT_CHECK(*lost == 1);  // 15 / 16 rounds to 0: at least 1
			}
		}
		PT_CHECK(losses == static_cast<int>(turns) - 1 && (b.condition & kTrapTurns) == 0);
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

}  // namespace

int main() {
	paralysis();
	roar();
	batonPass();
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
	braveBird();
	closeCombat();
	doubleHit();
	foresight();
	meanLook();
	futureSight();
	imprison();
	magnetRise();
	gyroBall();
	captivate();
	haze();
	jumpKick();
	pursuit();
	levelDamageUntouched();
	focusEnergy();
	poisonGas();
	fakeOut();
	mudSport();
	ancientPower();
	aquaRing();
	minimize();
	wakeUpSlap();
	metronome();
	return test::finish("battle_effects_test");
}
