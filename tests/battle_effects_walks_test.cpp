// The rules the story walks met: two-turn moves that hide nobody, a called move that holds its user, Assist from a bench, Roar before its
// target, a flinch asleep or confused (docs/re/battle-moves.md).

#include "battle_effects_test.h"
#include "battle_fixture.h"
#include "rom_fixture.h"
#include "sim/battle/turn.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <optional>

using namespace pt;
using namespace pt::test::battle;

namespace {

constexpr std::uint16_t kSplash = 150, kHit = 33, kCharge = 13, kCaller = 118;

Data plain() {
	Data d = data();
	d.moves[kSplash] = mv(Effect::Splash, 2, 0, raw(Type::Normal), 0);
	d.moves[kSplash].target = raw(Target::User);
	return d;
}

// Two with 200 HP, the player's with `move`, the faster, and the wild one doing nothing.
BattleState two(std::uint16_t move) {
	BattleState s = wild(3);
	for (Battler &b : s.battlers) {
		b.hp = b.maxHp = 200;
		b.moves = {kSplash, 0, 0, 0};
		b.pp = {20, 0, 0, 0};
		b.ability = 0;
		b.types = {raw(Type::Normal), raw(Type::Normal)};
	}
	s.battlers[0].moves[0] = move;
	s.battlers[0].speed = 100;
	s.battlers[1].speed = 10;
	return s;
}

// A turn's step, with what refused it printed.
Result<Turn> go(BattleState &s, const Data &d, std::optional<std::uint8_t> theirs = {}) {
	auto t = step(s, {.enemySlot = theirs}, d);
	if (!t) {
		std::printf("battle_effects_walks_test: %s\n", t.error().message.c_str());
	}
	return t;
}

// A turn to charge, one to strike: the PP goes once, and Skull Bash raises Defence with its charge.
void charges() {
	for (const Effect e : {Effect::RazorWind, Effect::SkullBash, Effect::SkyAttack}) {
		Data d = plain();
		d.moves[kCharge] = mv(e, 0, 80, raw(Type::Normal), 100);
		BattleState s = two(kCharge);
		PT_CHECK(go(s, d).has_value() && s.battlers[1].hp == 200 && s.battlers[0].pp[0] == 19);
		PT_CHECK((s.battlers[0].condition & kChargeLock) != 0 && s.battlers[0].stages[Defence] == (e == Effect::SkullBash ? 7 : 6));
		PT_CHECK(go(s, d).has_value() && s.battlers[1].hp < 200 && s.battlers[0].pp[0] == 19);
		PT_CHECK((s.battlers[0].condition & kChargeLock) == 0 && s.battlers[0].stages[Defence] == (e == Effect::SkullBash ? 7 : 6));
	}
}

// Copycat calls a move that charges: the next turn strikes with it, though the user does not know it, and no PP goes.
void calledHolds() {
	Data d = plain();
	d.moves[kCharge] = mv(Effect::RazorWind, 0, 80, raw(Type::Normal), 100);
	d.moves[kCaller] = mv(Effect::Copycat, 2, 0, raw(Type::Normal), 100);
	d.moves[kCaller].target = raw(Target::Varies);
	BattleState s = two(kCaller);
	s.battleLast = kCharge;
	const auto charging = go(s, d);
	PT_CHECK(charging && !charging->actions.empty() && charging->actions[0].calledBy == kCaller);
	PT_CHECK(heldByCalled(s.battlers[0]) && s.battlers[0].called == kCharge && s.battlers[1].hp == 200);
	PT_CHECK(lockedSlot(s.battlers[0], d) == 0);
	const auto turn = go(s, d);
	PT_CHECK(turn && !turn->actions.empty() && turn->actions[0].move == kCharge && s.battlers[1].hp < 200 && s.battlers[0].pp[0] == 19);
	PT_CHECK(!heldByCalled(s.battlers[0]) && turn && !turn->actions.empty() && turn->actions[0].calledBy == 0);  // not called again
}

// Assist takes the one move a member on the bench knows; or one that fell; with a member not known it is
// refused.
void assistsFromBench() {
	Data d = plain();
	d.moves[kCaller] = mv(Effect::Assist, 2, 0, raw(Type::Normal), 100);
	d.moves[kCaller].target = raw(Target::Varies);
	BattleState s = two(kCaller);
	s.playerBench[0] = s.battlers[1];
	s.playerBench[0].moves = {kHit, 0, 0, 0};
	s.playerBenchMember[0] = 1;
	s.playerReserves = 1;
	s.playerParty = 2;
	BattleState fallen = s, alone = two(kCaller);
	const auto turn = go(s, d);
	PT_CHECK(turn && !turn->actions.empty() && turn->actions[0].move == kHit && turn->actions[0].calledBy == kCaller);
	fallen.playerParty = 3;
	PT_CHECK(!step(fallen, {}, d));
	// The fallen one's moves, before those of the bench by its place.
	fallen.playerBench[0].moves = {kCaller, 0, 0, 0};
	d.uncallable = {kCaller};
	fallen.fallen[0][2] = {kHit, 0, 0, 0};
	const auto lent = step(fallen, {}, d);
	PT_CHECK(lent && !lent->actions.empty() && lent->actions[0].move == kHit);
	// A trainer's that fell is kept as the next comes in, but for one with a move of Mimic's.
	for (const bool mimicked : {false, true}) {
		BattleState theirs = two(kHit);
		theirs.kind = Kind::Trainer;
		theirs.reserve[0] = theirs.battlers[1];
		theirs.reserveMember[0] = 1;
		theirs.reserves = 1;
		theirs.enemyParty = 2;
		theirs.battlers[1].hp = 0;
		theirs.battlers[1].moves = {kHit, 0, 0, 0};
		theirs.battlers[1].counters = mimicked ? kMimickedFirst : 0;
		theirs.over = true;
		PT_CHECK(sendInNext(theirs, d) && theirs.fallen[1][0][0] == (mimicked ? 0 : kHit) && theirs.fallen[1][1][0] == 0);
	}
	const auto fails = go(alone, d);
	PT_CHECK(fails && !fails->actions.empty() && !fails->actions[0].hit && fails->actions[0].calledBy == 0);
}

// Roar by the faster one: the newcomer does not act in the turn.
void roarsFirst() {
	Data d = plain();
	d.moves[kCharge] = mv(Effect::Roar, 2, 0, raw(Type::Normal), 100, -6);
	BattleState s = two(kCharge);
	s.kind = Kind::Trainer;
	s.battlers[1].moves[0] = kCharge;
	s.reserve[0] = s.battlers[1];
	s.reserve[0].species = 16;
	s.reserveMember[0] = 1;
	s.reserves = 1;
	s.enemyParty = 2;
	const auto turn = go(s, d, 0);
	PT_CHECK(turn && turn->forcedIn == 1 && turn->driven[1] && s.battlers[1].species == 16);
	PT_CHECK(turn && std::ranges::none_of(turn->actions, [](const Action &a) { return a.battler == 1; }));
}

// A flinch comes before the confusion, whose turns stay, and after the sleep, whose turns go.
void flinchesDazed() {
	constexpr std::uint32_t kDazedTurns = 3;
	Data d = plain();
	d.moves[kCharge] = mv(Effect::FakeOut, 0, 40, raw(Type::Normal), 100, 1);
	d.moves[kCharge].effectChance = 100;
	BattleState s = two(kCharge);
	s.battlers[1].condition |= kDazedTurns;
	BattleState asleep = two(kCharge);
	asleep.battlers[1].status = 2;
	const auto turn = go(s, d);
	PT_CHECK(turn && turn->flinched[1] && (s.battlers[1].condition & kConfusionTurns) == kDazedTurns);
	const auto slept = go(asleep, d);
	PT_CHECK(slept && slept->slept[1] && (asleep.battlers[1].status & kSleepTurns) == 1);
}

}  // namespace

void walkRules() {
	charges();
	calledHolds();
	assistsFromBench();
	roarsFirst();
	flinchesDazed();
}
