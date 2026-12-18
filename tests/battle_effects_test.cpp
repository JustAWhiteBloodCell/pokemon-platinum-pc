// Move effects and the before-move checks on synthetic moves (docs/re/battle.md): paralysis, confusion,
// drain, sleep, Thunder Wave, burn and poison, stat drops, Bide, Calm Mind, Lucky Chant, Lock-On, Brave
// Bird, Close Combat, Double Hit, Foresight, Mean Look, Future Sight and Imprison. The other moves are in
// battle_effects_moves_test.cpp; one executable.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "battle_fixture.h"
#include "battle_effects_test.h"
#include "rom/rom.h"
#include "rom_fixture.h"
#include "sim/battle/turn.h"
#include "sim/rng.h"

using namespace pt;
using namespace pt::test::battle;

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
	// Refused: another condition bit, a run while confused. Confused and paralysed is played: the paralysis draw
	// comes only after the confusion draw (battle.md, Confusion beside a status).
	BattleState other = wild(5);
	other.battlers[1].condition = 0x80;
	PT_CHECK(!step(other, {}, d));
	BattleState both = wild(5);
	both.battlers[1].condition = 3;
	both.battlers[1].status = kParalysed;
	PT_CHECK(step(both, {}, d).has_value());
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
	hurt.ability = raw(Ability::Heatproof);  // a burn's loss halved again, at least 1; poison's not
	PT_CHECK(residual(hurt) == 5);
	hurt.status = kPoisoned;
	PT_CHECK(residual(hurt) == 10);
	hurt.status = kBurned;
	hurt.maxHp = 15;
	PT_CHECK(residual(hurt) == 1);
	hurt.ability = 0;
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
		auto lowered = chanceToLower(r, user, target, acid, false);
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
	PT_CHECK(chanceToLower(r, user, target, mud, false) == false && target.stages[Accuracy] == 0 && r.state == after(7, 1));
	target.stages[Accuracy] = 6;
	target.ability = 51;  // Keen Eye
	PT_CHECK(chanceToLower(r, user, target, mud, false) == false && target.stages[Accuracy] == 6);
	target.ability = 0;
	target.hp = 0;
	PT_CHECK(chanceToLower(r, user, target, mud, false) == false && target.stages[Accuracy] == 6);
	target.hp = 10;
	target.ability = 29;  // Clear Body
	PT_CHECK(!chanceToLower(r, user, target, mud, false).has_value());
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

// Counter and Mirror Coat (battle-moves.md, Counter and Mirror Coat): twice the last hit of their class taken
// this turn, at its dealer; with no such hit, a miss.
void counterTurns() {
	constexpr std::uint16_t kCounter = 68, kMirrorCoat = 243, kTackle = 33, kGust = 16;
	constexpr std::int8_t kLast = -5;  // their priority
	Data d = data();
	d.moves[kCounter] = mv(Effect::Counter, raw(MoveKind::Physical), 1, 0, 100, kLast);
	d.moves[kMirrorCoat] = mv(Effect::MirrorCoat, raw(MoveKind::Special), 1, 0, 100, kLast);
	// not the ROM's: Gust as Normal
	d.moves[kGust] = mv(Effect::PlainDamage, raw(MoveKind::Special), 40, 0, 100);
	for (const std::uint16_t answer : {kCounter, kMirrorCoat}) {
		d.moves[answer].target = raw(Target::Varies);
	}
	int answered = 0;
	const std::array cases{std::tuple{kCounter, kTackle, true}, std::tuple{kCounter, kGust, false},
	                       std::tuple{kMirrorCoat, kGust, true}, std::tuple{kMirrorCoat, kTackle, false}};
	for (const auto &[answer, foe, works] : cases) {
		for (std::uint32_t seed = 0; seed < 20; ++seed) {
			BattleState s = wild(seed);
			s.battlers[0].moves = {answer, 0, 0, 0};
			s.battlers[1].moves = {foe, 0, 0, 0};
			s.battlers[0].hp = s.battlers[0].maxHp = 200;
			s.battlers[1].hp = s.battlers[1].maxHp = 200;
			auto t = step(s, {.enemySlot = 0}, d);
			PT_CHECK(t && t->actions.size() == 2 && t->actions[1].battler == 0);
			if (!t || t->actions.size() != 2) {
				continue;
			}
			const Action &hit = t->actions[0], &back = t->actions[1];
			const bool expect = works && hit.hit && hit.damage != 0;
			PT_CHECK(back.hit == (expect && back.hit) && (back.hit || back.damage == 0));
			PT_CHECK(!back.hit || (back.damage == 2 * hit.damage && back.target == 1));
			answered += back.hit;
			PT_CHECK(works || !back.hit);
		}
	}
	PT_CHECK(answered > 0);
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

// Hammer Arm (battle-moves.md, Hammer Arm): the user's speed one stage down, no draw, also as the target faints; at
// its floor it stays.
void hammerArm() {
	Data d = data();
	constexpr std::uint16_t kHammerArm = 118;  // Close Combat's place in the fixture, as Normal
	d.moves[kHammerArm] = mv(Effect::HammerArm, 0, 100, 0, 100);
	using Row = std::array<std::uint16_t, 3>;  // the user's speed stage, the foe's HP, the stage after
	for (const auto &[speed, foeHp, want] : std::array<Row, 3>{{{6, 300, 5}, {6, 1, 5}, {0, 300, 0}}}) {
		BattleState s = wild(4);
		s.battlers[0].moves = {kHammerArm, 0, 0, 0};
		s.battlers[0].stages[Speed] = static_cast<std::uint8_t>(speed);
		s.battlers[1].hp = s.battlers[1].maxHp = foeHp;
		auto t = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t && s.battlers[0].stages[Speed] == want && s.battlers[0].stages[Defence] == kNeutralStage);
	}
}

// Power Swap and Guard Swap (battle-moves.md, Power Swap and Guard Swap): the user and the target swap two stages.
void swaps() {
	Data d = data();
	constexpr std::uint16_t kSwapMove = 118;  // Close Combat's place in the fixture
	for (const Effect e : {Effect::PowerSwap, Effect::GuardSwap}) {
		d.moves[kSwapMove] = mv(e, 2, 0, 0, 0);
		const bool power = e == Effect::PowerSwap;
		const Stage first = power ? Attack : Defence, second = power ? SpAttack : SpDefence;
		const Stage other = power ? Defence : Attack;
		BattleState s = wild(4);
		s.battlers[0].moves = {kSwapMove, 0, 0, 0};
		s.battlers[1].stages[first] = 8;
		s.battlers[1].stages[second] = 4;
		s.battlers[1].stages[other] = 9;
		s.battlers[1].hp = s.battlers[1].maxHp = 300;
		auto t = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t.has_value());
		PT_CHECK(s.battlers[0].stages[first] == 8 && s.battlers[0].stages[second] == 4);
		PT_CHECK(s.battlers[1].stages[first] == kNeutralStage && s.battlers[1].stages[second] == kNeutralStage);
		PT_CHECK(s.battlers[0].stages[other] == kNeutralStage && s.battlers[1].stages[other] == 9);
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

// Skill Link (battle.md, Abilities): a multi-hit move strikes five times with no count draw.
void skillLink() {
	Data d = data();
	d.moves[119] = mv(Effect::MultiHit, 0, 15, 0, 100);
	BattleState s = wild(5);
	s.battlers[0].moves = {119, 0, 0, 0};
	s.battlers[0].ability = raw(Ability::SkillLink);
	s.battlers[1].hp = s.battlers[1].maxHp = 300;
	auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t.has_value());
	for (const Action &a : t ? t->actions : std::vector<Action>{})
		if (a.battler == 0)
			PT_CHECK(a.hit && a.strikes == kSkillLinkStrikes);
}

// Attract (battle-moves.md, Attract): a target of the user's other gender is infatuated with the user; one of its
// own gender is not.
void attract() {
	Data d = data();
	d.moves[119] = mv(Effect::Attract, 0, 15, 0, 100);
	constexpr std::uint8_t kEven = 127;  // a gender ratio: female below it in the personality's low byte
	for (formats::SpeciesRecord &r : d.species) {
		r.genderRatio = kEven;
	}
	constexpr std::uint32_t kMaleLow = 0xFF, kFemaleLow = 0x00;
	for (const std::uint32_t foeLow : {kFemaleLow, kMaleLow}) {
		BattleState s = wild(5);
		s.battlers[0].personality = (s.battlers[0].personality & ~0xFFu) | kMaleLow;
		s.battlers[1].personality = (s.battlers[1].personality & ~0xFFu) | foeLow;
		s.battlers[0].moves = {119, 0, 0, 0};
		s.battlers[1].moves = {45, 0, 0, 0};
		s.battlers[1].hp = s.battlers[1].maxHp = 300;
		PT_CHECK(step(s, {.enemySlot = 0}, d).has_value());
		PT_CHECK(s.battlers[1].condition == (foeLow == kFemaleLow ? kInfatuatedBy << 0 : 0u));
	}
}

// Destiny Bond (battle-moves.md, Destiny Bond): a bonded foe knocked out by the player's hit takes the player down
// with it; with the bond ended, the player stands. The bond ends as its holder next acts.
void destinyBond() {
	const Data d = data();
	for (const bool bond : {true, false}) {
		BattleState s = wild(5);
		s.battlers[0].moves = {33, 0, 0, 0};
		s.battlers[1].moves = {45, 0, 0, 0};
		s.battlers[1].hp = 1;
		s.battlers[1].speed = 1;  // the player first: the bond is still on the foe as it falls
		s.battlers[1].condition = bond ? kDestinyBond : 0;
		auto t = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t && s.battlers[1].hp == 0 && (s.battlers[0].hp == 0) == bond && t->bonded[0] == bond);
	}
	BattleState s = wild(5);
	s.battlers[0].moves = {45, 0, 0, 0};
	s.battlers[1].moves = {45, 0, 0, 0};
	s.battlers[1].hp = s.battlers[1].maxHp = 300;
	s.battlers[1].condition = kDestinyBond;
	PT_CHECK(step(s, {.enemySlot = 0}, d) && (s.battlers[1].condition & kDestinyBond) == 0);
}

// Truant (battle.md, Abilities): on the field from the start, it acts on even turns and loafs on odd ones, using
// no PP.
void truant() {
	const Data d = data();
	BattleState s = wild(7);
	s.battlers[1].ability = raw(Ability::Truant);
	s.battlers[1].moves = {33, 0, 0, 0};
	s.battlers[1].pp = {35, 0, 0, 0};
	s.battlers[0].moves = {45, 0, 0, 0};
	s.battlers[0].hp = s.battlers[0].maxHp = s.battlers[1].hp = s.battlers[1].maxHp = 300;
	for (std::uint32_t k = 0; k < 4; ++k) {
		const std::uint8_t pp = s.battlers[1].pp[0];
		auto t = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t && t->loafed[1] == (k % 2 == 1) && (s.battlers[1].pp[0] == pp) == (k % 2 == 1));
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

// No Guard on either battler (battle.md, Abilities): every move hits, its accuracy draw still made: a wild
// turn of two damaging moves draws 21 times, as when both hit.
void noGuard() {
	const Data d = data();
	for (std::uint32_t seed = 0; seed < 200; ++seed) {
		BattleState g = wild(seed);
		g.battlers[1].moves = {33, 0, 0, 0};
		g.battlers[1].pp = {35, 0, 0, 0};
		g.battlers[seed % 2].ability = raw(Ability::NoGuard);
		auto gt = step(g, {}, d);
		PT_CHECK(gt && gt->actions[0].hit && (g.over || (gt->actions[1].hit && g.rng.state == after(seed, 21))));
	}
}

int main() {
	paralysis();
	noGuard();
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
	counterTurns();
	calmMind();
	luckyChantTurns();
	lockOnTurns();
	braveBird();
	closeCombat();
	hammerArm();
	swaps();
	doubleHit();
	skillLink();
	attract();
	destinyBond();
	truant();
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
	psywave();
	focusEnergy();
	poisonGas();
	fakeOut();
	mudSport();
	ancientPower();
	aquaRing();
	minimize();
	perishFaint();
	torment();
	touchAtFaint();
	chlorophyll();
	wakeUpSlap();
	metronome();
	return test::finish("battle_effects_test");
}
