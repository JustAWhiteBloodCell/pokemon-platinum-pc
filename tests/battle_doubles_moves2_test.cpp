// Double battle moves, second part: Rain Dance and Hail to Selfdestruct and Rollout (docs/re/battle-
// doubles.md; battle-moves.md).

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <map>
#include <optional>
#include <set>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "record_format.h"
#include "battle_doubles.h"
#include "rom/rom.h"
#include "rom_fixture.h"
#include "sim/battle.h"

using namespace pt;
using namespace pt::sim::battle;
using formats::move::Move;

// Rain Dance and Hail (battle-moves.md, Rain Dance and Hail): rain makes a Water move's damage x 15 / 10 and
// a Fire move's / 2; hail takes a sixteenth of the maximum HP from all but Ice types; each fails while up and
// puts itself in place of the other.
void rainAndHail() {
	Data d = data();
	constexpr std::uint16_t kRainMove = 97, kHailMove = 98;  // not the ROM's numbers
	d.moves[kRainMove] = mv(raw(Effect::RainDance), raw(MoveKind::Status), 0, raw(Target::Field));
	d.moves[kHailMove] = mv(raw(Effect::Hail), raw(MoveKind::Status), 0, raw(Target::Field));
	BattleState s = four(20, 10, 19, 9, 0x4A11);
	s.battlers[0].moves = {kHailMove, kRainMove, 45, 0};
	s.battlers[0].pp = {5, 5, 35, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	s.battlers[1].types = {raw(Type::Ice), raw(Type::Ice)};
	auto t = step(s, {.player = {Choice{0, 0}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.weather == Weather::Hail && t->sanded[0] == 100 / kSandShare && t->sanded[1] == 0);
	t = step(s, {.player = {Choice{0, 0}, Choice{0, 1}}}, d);  // again while up: it fails
	const auto again = actionBy(t, 0);
	PT_CHECK(again && !again->hit && s.weatherLeft == kWeatherTurns - 2);
	t = step(s, {.player = {Choice{1, 0}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.weather == Weather::Rain && t->sanded[0] == 0);
	Move fire = mv(0, raw(MoveKind::Special), 40, raw(Target::Chosen)), water = fire;
	fire.type = raw(Type::Fire);
	water.type = raw(Type::Water);
	const auto dealt = [&](const Move &m, Weather w) {
		auto x =
			damage(s.battlers[0], s.battlers[2], m, d.types, false, kRandomTop, false, Screened::None, w);
		return x ? int(*x) - int(kFormulaBase) : -1;
	};
	const int base = dealt(water, Weather::None);
	PT_CHECK(base > 0 && dealt(water, Weather::Rain) == base * 15 / 10 &&
	         dealt(fire, Weather::Rain) == base / 2 && dealt(water, Weather::Hail) == base);
}

// Chatter (battle-moves.md, Chatter): plain damage by a battler that is not Chatot; the player's Chatot is
// refused, and a foe Chatot draws for its confusion chance.
void chatter() {
	Data d = data();
	constexpr std::uint16_t kChatterMove = 97;  // not the ROM's number
	d.moves[kChatterMove] = mv(raw(Effect::Chatter), raw(MoveKind::Special), 60, raw(Target::Chosen));
	BattleState s = four(20, 10, 19, 9, 0xC4A7);
	s.battlers[0].moves = {kChatterMove, 0, 0, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	BattleState chatot = s;
	const auto a = actionBy(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d), 0);
	PT_CHECK(a && a->hit && a->damage > 0 && s.battlers[1].condition == 0);
	BattleState foe = chatot;
	chatot.battlers[0].species = kChatot;
	PT_CHECK(!step(chatot, {.player = {Choice{0, 1}, Choice{0, 1}}}, d));
	// A foe Chatot draws once more than another foe, for its confusion chance.
	foe.battlers[1].moves = {kChatterMove, 0, 0, 0};
	BattleState other = foe;
	foe.battlers[1].species = kChatot;
	PT_CHECK(step(foe, {.player = {Choice{0, 1}, Choice{0, 1}}}, d) &&
	         step(other, {.player = {Choice{0, 1}, Choice{0, 1}}}, d) && foe.rng != other.rng);
}

// Uproar (battle-moves.md, Uproar): its first hit sets 3 to 6 turns, which lock the user with no PP spent;
// each turn's end lowers them by 1.
void uproar() {
	Data d = data();
	constexpr std::uint16_t kUproarMove = 97;  // not the ROM's number
	d.moves[kUproarMove] = mv(raw(Effect::Uproar), raw(MoveKind::Physical), 50, raw(Target::RandomFoe));
	BattleState s = four(20, 10, 19, 9, 0x0B0A);
	s.battlers[0].moves = {kUproarMove, 45, 0, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	const std::uint32_t turns = (s.battlers[0].condition & kUproarTurns) >> kUproarShift;
	PT_CHECK(t && turns >= kUproarLeast - 1 && turns <= kUproarLeast + kUproarSpread - 2);
	const auto began = actionBy(t, 0);
	const auto goesOn = t ? std::ranges::find(t->ends, Turn::EndStep::Kind::Uproar, &Turn::EndStep::kind) : decltype(t->ends.begin()){};
	PT_CHECK(t && began && began->uproars && goesOn != t->ends.end() && goesOn->battler == 0 && goesOn->count == turns);
	const auto pp = s.battlers[0].pp[0];
	t = step(s, {.player = {Choice{1, 1}, Choice{0, 1}}}, d);  // the slot asked for is not the one used
	const auto locked = actionBy(t, 0);
	PT_CHECK(locked && !locked->uproars && locked->move == kUproarMove && s.battlers[0].pp[0] == pp &&
	         (s.battlers[0].condition & kUproarTurns) >> kUproarShift == turns - 1);
}

// Stealth Rock (battle-moves.md, Stealth Rock): rocks on the foes' side, failing while there; a member coming
// in there loses its maximum HP over 8 at a neutral Rock score, over 2 at four times; nothing with Magic
// Guard.
void stealthRock() {
	Data d = data();
	constexpr std::uint16_t kRockMove = 97;  // not the ROM's number
	d.moves[kRockMove] = mv(raw(Effect::StealthRock), raw(MoveKind::Status), 0, raw(Target::FoeSide));
	BattleState s = four(20, 30, 19, 9, 0x5704);
	s.battlers[1].moves = {kRockMove, 0, 0, 0};
	s.battlers[1].pp = {5, 0, 0, 0};
	s.battlers[3].moves = {45, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.rocks[0] && !s.rocks[1]);
	s.battlers[0].hp = 0;
	s.replacing = 0;
	s.playerReserves = 2;
	PT_CHECK(replace(s, 0, fighter(9), d) && s.battlers[0].hp == 100 - 100 / 8);
	constexpr std::uint8_t kSuper = 20;  // the chart's factor in tenths
	d.types.rows = {{raw(Type::Rock), raw(Type::Fire), kSuper}, {raw(Type::Rock), raw(Type::Flying), kSuper}};
	Battler weak = fighter(9);
	weak.types = {raw(Type::Fire), raw(Type::Flying)};
	s.battlers[0].hp = 0;
	s.replacing = 0;
	PT_CHECK(replace(s, 0, weak, d) && s.battlers[0].hp == 100 / 2);
	Battler guarded = fighter(9);
	guarded.ability = raw(Ability::MagicGuard);
	s.battlers[0].hp = 0;
	s.replacing = 0;
	s.playerReserves = 1;
	PT_CHECK(replace(s, 0, guarded, d) && s.battlers[0].hp == 100);
}

// Flail and Reversal (battle-moves.md, Flail and Reversal): the less HP the user has left, the more power.
void flail() {
	Data d = data();
	constexpr std::uint16_t kFlailMove = 99;  // not the ROM's number
	d.moves[kFlailMove] = mv(raw(Effect::Flail), raw(MoveKind::Physical), 1, raw(Target::Chosen));
	const auto dealt = [&](std::uint16_t hp) {
		BattleState s = four(20, 10, 19, 9, 0xF1A1);
		for (Battler &b : s.battlers) {
			b.maxHp = 300;
			b.hp = 300;
		}
		s.battlers[0].hp = hp;
		s.battlers[0].moves = {kFlailMove, 0, 0, 0};
		s.battlers[2].moves = s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
		const auto a = actionBy(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d), 0);
		return a ? int(a->damage) : -1;
	};
	// 64ths of 300: 4 HP gives 0, raised to 1 (200); 20 gives 4 (150); 100 gives 21 (80); 300 gives 64 (20).
	const int least = dealt(4), low = dealt(20), mid = dealt(100), full = dealt(300);
	PT_CHECK(full > 0 && mid > full && low > mid && least > low);
}

// Protect and Detect (battle-moves.md, Protect and Detect): a protected battler is missed by a move that
// respects it; each use in a row halves the chance, and a failure starts the count again; the last to act
// fails; Feint lifts it.
void protect() {
	Data d = data();
	constexpr auto kProtectMove = static_cast<std::uint16_t>(MoveId::Protect);
	constexpr std::uint16_t kFeintMove = 94;  // not the ROM's number
	constexpr std::int8_t kProtectPriority = 3, kFeintPriority = 2;
	d.moves.resize(kProtectMove + 1u);
	d.moves[kProtectMove] = mv(raw(Effect::Protect), raw(MoveKind::Status), 0, raw(Target::User), kProtectPriority);
	d.moves[kFeintMove] = mv(raw(Effect::Feint), raw(MoveKind::Physical), 50, raw(Target::Chosen), kFeintPriority);
	d.moves[33].flags = kProtectable;
	BattleState s = four(20, 10, 19, 9, 0x9707);
	s.battlers[0].moves = {kProtectMove, 0, 0, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	s.battlers[1].moves = s.battlers[3].moves = {33, 0, 0, 0};
	std::uint8_t uses = 0;
	bool failed = false;
	for (int turn = 0; turn < 8; ++turn) {
		const std::uint16_t hp = s.battlers[0].hp;
		auto t = step(s, {.player = {Choice{0, 0}, Choice{0, 1}}}, d);
		const auto a = actionBy(t, 0);
		PT_CHECK(a.has_value());
		if (!a) {
			return;
		}
		failed = failed || !a->hit;
		uses = a->hit ? static_cast<std::uint8_t>(std::min(uses + 1, 3)) : 0;
		PT_CHECK(s.protects[0] == uses && (!a->hit || s.battlers[0].hp == hp));
	}
	PT_CHECK(failed);
	BattleState last = four(20, 10, 19, 9, 0x9707);
	for (Battler &b : last.battlers) {
		b.moves = {kProtectMove, 0, 0, 0};
	}
	auto t = step(last, {.player = {Choice{0, 0}, Choice{0, 2}}}, d);
	const auto slowest = actionBy(t, 3);
	PT_CHECK(slowest && !slowest->hit && last.protects[3] == 0);
	BattleState feint = four(20, 10, 19, 9, 0x9707);
	feint.battlers[0].moves = feint.battlers[2].moves = {kProtectMove, 0, 0, 0};
	feint.battlers[1].moves = feint.battlers[3].moves = {kFeintMove, 0, 0, 0};
	t = step(feint, {.player = {Choice{0, 0}, Choice{0, 2}}}, d);
	const auto struck = actionBy(t, 1);  // the faster foe's Feint meets a protection, whichever it aims at
	PT_CHECK(struck && struck->hit && struck->damage > 0);
}

// Taunt (battle-moves.md, Taunt): 3 to 5 turns, counting the turn's end of the use; it fails at a target
// already taunted; a taunted battler's move of power 0 is barred as it comes, and cannot be chosen.
void taunt() {
	Data d = data();
	constexpr std::uint16_t kTauntMove = 93;  // not the ROM's number
	constexpr std::int8_t kTauntPriority = 1;  // so it comes before the foes' Growl
	d.moves[kTauntMove] = mv(raw(Effect::Taunt), raw(MoveKind::Status), 0, raw(Target::Chosen), kTauntPriority);
	BattleState s = four(20, 10, 19, 9, 0x7A07);
	s.battlers[0].moves = {kTauntMove, 33, 0, 0};
	s.battlers[2].moves = {33, 0, 0, 0};
	s.battlers[1].moves = {45, 0, 0, 0};  // Growl alone: barred once taunted
	s.battlers[3].moves = {33, 0, 0, 0};
	s.battlers[1].pp = {35, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 3}}}, d);
	PT_CHECK(t && t->barred[1] && s.taunted[1] >= kTauntLeast - 1 && s.taunted[1] <= kTauntMost - 1 &&
	         s.battlers[1].pp[0] == 35);
	const std::uint8_t left = s.taunted[1];
	PT_CHECK(!step(s, {.player = {Choice{0, 1}, Choice{1, 3}}}, d));  // the AI's only move is barred
	BattleState again = four(20, 10, 19, 9, 0x7A07);
	again.battlers[0].moves = {kTauntMove, 0, 0, 0};
	again.battlers[1].moves = again.battlers[3].moves = again.battlers[2].moves = {33, 0, 0, 0};
	again.taunted[1] = left;
	t = step(again, {.player = {Choice{0, 1}, Choice{0, 3}}}, d);
	const auto failed = actionBy(t, 0);
	PT_CHECK(failed && !failed->hit && again.taunted[1] == left - 1);
	BattleState chosen = four(20, 10, 19, 9, 0x7A07);
	chosen.battlers[0].moves = {45, 33, 0, 0};
	chosen.battlers[0].pp = {35, 35, 0, 0};
	chosen.battlers[2].moves = chosen.battlers[1].moves = chosen.battlers[3].moves = {33, 0, 0, 0};
	chosen.taunted[0] = kTauntLeast;
	PT_CHECK(!step(chosen, {.player = {Choice{0, 1}, Choice{0, 3}}}, d));
	PT_CHECK(step(chosen, {.player = {Choice{1, 1}, Choice{0, 3}}}, d) && chosen.taunted[0] == kTauntLeast - 1);
}

// Curse (battle-moves.md, Curse): another user's Speed down, Attack and Defence up; a Ghost pays half its
// maximum HP to curse the target, which loses a quarter at each turn's end, and fails at a target already
// cursed.
void curse() {
	Data d = data();
	constexpr std::uint16_t kCurseMove = 92;  // not the ROM's number
	d.moves[kCurseMove] = mv(raw(Effect::Curse), raw(MoveKind::Status), 0, raw(Target::Chosen));
	d.moves[kCurseMove].accuracy = 0;
	BattleState s = four(20, 10, 19, 9, 0xC025);
	s.battlers[0].moves = {kCurseMove, 0, 0, 0};
	s.battlers[2].moves = s.battlers[1].moves = s.battlers[3].moves = {33, 0, 0, 0};  // Tackle: no stage change
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t && s.battlers[0].stages[Speed] == kNeutralStage - 1 && s.battlers[0].stages[Attack] == kNeutralStage + 1 &&
	         s.battlers[0].stages[Defence] == kNeutralStage + 1);
	BattleState g = four(20, 10, 19, 9, 0xC025);
	g.battlers[0].types = {raw(Type::Ghost), raw(Type::Ghost)};
	g.battlers[0].moves = {kCurseMove, 0, 0, 0};
	g.battlers[2].moves = g.battlers[1].moves = g.battlers[3].moves = {45, 0, 0, 0};
	const std::uint16_t full = g.battlers[0].hp, foeMax = g.battlers[1].maxHp, foeHp = g.battlers[1].hp;
	t = step(g, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t && (g.battlers[1].condition & kCursed) != 0 && g.battlers[0].hp == full - g.battlers[0].maxHp / 2 &&
	         t->cursed[1] == foeMax / 4 && g.battlers[1].hp == foeHp - foeMax / 4);
	const std::uint16_t paid = g.battlers[0].hp;
	t = step(g, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);  // already cursed: it fails, and costs nothing
	const auto again = actionBy(t, 0);
	PT_CHECK(again && !again->hit && g.battlers[0].hp == paid);
}

// Spite (battle-moves.md, Spite): the target's last move loses 4 PP, or what it has left; with no last move
// it fails.
void spite() {
	Data d = data();
	constexpr std::uint16_t kSpiteMove = 91;  // not the ROM's number
	constexpr std::uint8_t kLow = 2;
	d.moves[kSpiteMove] = mv(raw(Effect::Spite), raw(MoveKind::Status), 0, raw(Target::Chosen));
	BattleState s = four(20, 10, 19, 9, 0x5917);
	s.battlers[0].moves = {kSpiteMove, 0, 0, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	s.battlers[1].moves = s.battlers[3].moves = {33, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);  // battler 1 has not moved yet: it fails
	const auto first = actionBy(t, 0);
	PT_CHECK(first && !first->hit && s.used[1] == 33);
	const std::uint8_t pp = s.battlers[1].pp[0];
	t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	const auto second = actionBy(t, 0);
	PT_CHECK(second && second->told == 33 && second->cut == kSpitePp);
	PT_CHECK(second && second->hit && s.battlers[1].pp[0] == pp - kSpitePp - 1);  // its own use takes 1 too
	s.battlers[1].pp[0] = kLow;
	s.battlers[1].speed = 30;  // first now: its Tackle leaves 1, and Spite takes that
	t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	const auto third = actionBy(t, 0);
	PT_CHECK(third && third->hit && third->cut == 1 && s.battlers[1].pp[0] == 0);
}

// Gust (battle.md, Gust) is plain damage while no battler is in the air; Splash (battle.md, Splash) does nothing.
void gustAndSplash() {
	Data d = data();
	constexpr std::uint16_t kGustMove = 90, kSplashMove = 89;  // not the ROM's numbers
	d.moves[kGustMove] = mv(raw(Effect::Gust), raw(MoveKind::Physical), 35, raw(Target::Chosen));
	d.moves[kSplashMove] = mv(raw(Effect::Splash), raw(MoveKind::Status), 0, raw(Target::User));
	d.moves[kSplashMove].accuracy = 0;
	const auto run = [&](std::uint16_t move) {
		BattleState s = four(20, 10, 19, 9, 0x6057);
		s.battlers[0].moves = {move, 0, 0, 0};
		s.battlers[2].moves = s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
		auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		return t ? s : BattleState{};
	};
	const BattleState gust = run(kGustMove), tackle = run(33), splash = run(kSplashMove);
	PT_CHECK(gust.count == 4 && gust.battlers[1].hp == tackle.battlers[1].hp && gust.battlers[1].hp < 100);
	PT_CHECK(splash.count == 4 && splash.battlers[1].hp == 100 && splash.battlers[0].stages == tackle.battlers[0].stages);
}

// Charge (battle-moves.md, Charge): the mark, sp. def +1 even at a repeat, an Electric move at double power,
// and the mark gone after the next turn's end.
void charge() {
	Data d = data();
	constexpr std::uint16_t kChargeMove = 88, kSparkMove = 87;  // not the ROM's numbers
	d.moves[kChargeMove] = mv(raw(Effect::Charge), raw(MoveKind::Status), 0, raw(Target::User));
	d.moves[kChargeMove].accuracy = 0;
	d.moves[kChargeMove].type = raw(Type::Electric);
	d.moves[kSparkMove] = mv(raw(Effect::PlainDamage), raw(MoveKind::Physical), 40, raw(Target::Chosen));
	d.moves[kSparkMove].type = raw(Type::Electric);
	BattleState s = four(20, 10, 19, 9, 0xC4A6);
	s.battlers[0].moves = {kChargeMove, kSparkMove, 0, 0};
	s.battlers[0].pp = {20, 20, 0, 0};
	s.battlers[2].moves = s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
	PT_CHECK(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d).has_value());
	PT_CHECK((s.battlers[0].moveEffects & kCharged) != 0 && s.charged[0] == 1 && s.battlers[0].stages[SpDefence] == 7);
	PT_CHECK(charged(d.moves[kSparkMove], s.battlers[0]).power == 80);
	PT_CHECK(charged(d.moves[33], s.battlers[0]).power == 35);
	PT_CHECK(step(s, {.player = {Choice{1, 1}, Choice{0, 1}}}, d).has_value());
	PT_CHECK((s.battlers[0].moveEffects & kCharged) == 0 && s.charged[0] == 0 && s.battlers[1].hp < 100);
	s.battlers[0].stages[SpDefence] = kMaxStage;
	PT_CHECK(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d).has_value());
	PT_CHECK((s.battlers[0].moveEffects & kCharged) != 0 && s.battlers[0].stages[SpDefence] == kMaxStage);
}

// Magnitude (battle-moves.md, Magnitude): its bands, and one use that strikes every other battler.
void magnitude() {
	PT_CHECK(kMagnitudeBands.front().second == 10 && kMagnitudeBands.back().first == kMagnitudeSpan &&
	         kMagnitudeBands.back().second == 150);
	Data d = data();
	constexpr std::uint16_t kMagnitudeMove = 86;  // not the ROM's number
	d.moves[kMagnitudeMove] = mv(raw(Effect::Magnitude), raw(MoveKind::Physical), 1, raw(Target::AllOthers));
	d.moves[kMagnitudeMove].type = raw(Type::Ground);
	BattleState s = four(20, 10, 19, 9, 0x3A61);
	s.battlers[0].moves = {kMagnitudeMove, 0, 0, 0};
	s.battlers[2].moves = s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
	auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
	PT_CHECK(t.has_value() && s.battlers[1].hp < 100 && s.battlers[2].hp < 100 && s.battlers[3].hp < 100);
	PT_CHECK(s.battlers[0].hp == 100);
	const auto rolled = actionBy(t, 0);
	PT_CHECK(rolled && rolled->told >= 4 && rolled->told <= 10);
}

// Endeavor (battle-moves.md, Endeavor): the target's HP down to the user's; no change at a target with no
// more.
void endeavor() {
	Data d = data();
	constexpr std::uint16_t kEndeavorMove = 85;  // not the ROM's number
	d.moves[kEndeavorMove] = mv(raw(Effect::Endeavor), raw(MoveKind::Physical), 1, raw(Target::Chosen));
	const auto run = [&](std::uint16_t own) {
		BattleState s = four(20, 10, 19, 9, 0xE4DE);
		s.battlers[0].moves = {kEndeavorMove, 0, 0, 0};
		s.battlers[0].pp = {5, 0, 0, 0};
		s.battlers[0].hp = own;
		s.battlers[2].moves = s.battlers[1].moves = s.battlers[3].moves = {45, 0, 0, 0};
		auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		return t ? s : BattleState{};
	};
	const BattleState low = run(30), even = run(100);
	PT_CHECK(low.count == 4 && (low.battlers[1].hp == 30 || low.battlers[1].hp == 100));
	PT_CHECK(even.count == 4 && even.battlers[1].hp == 100);
}

// Rage (battle-moves.md, Rage): a hit leaves the mark, each later hit on the user raises its attack, and the
// mark goes as it acts with another move; the attack it gained stays.
void rage() {
	Data d = data();
	constexpr std::uint16_t kRageMove = 84;  // not the ROM's number
	d.moves[kRageMove] = mv(raw(Effect::Rage), raw(MoveKind::Physical), 20, raw(Target::Chosen));
	BattleState s = four(20, 10, 19, 9, 0x2A6E);
	s.battlers[0].moves = {kRageMove, 33, 0, 0};
	s.battlers[0].pp = {20, 35, 0, 0};
	s.battlers[2].moves = {45, 0, 0, 0};
	s.battlers[1].moves = s.battlers[3].moves = {33, 0, 0, 0};
	s.battlers[1].speed = s.battlers[3].speed = 5;  // the foes strike after the Rage
	PT_CHECK(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d).has_value());
	const std::uint8_t raised = s.battlers[0].stages[Attack];
	PT_CHECK((s.battlers[0].condition & kRaging) != 0 && raised > kNeutralStage && s.battlers[0].hp < 100);
	// wiped as the raging battler chooses another move (battle-moves.md, Rage)
	s.battlers[0].condition |= kCurled;
	PT_CHECK(step(s, {.player = {Choice{1, 1}, Choice{0, 1}}}, d).has_value());
	PT_CHECK(s.battlers[0].condition == 0 && s.battlers[0].stages[Attack] >= raised);
}

// Hidden Power (battle-moves.md, Hidden Power): its type and power from the IVs.
void hiddenPower() {
	Move m = mv(raw(Effect::HiddenPower), raw(MoveKind::Special), 1, raw(Target::Chosen));
	Battler b = fighter(10);
	b.ivs = 0;
	PT_CHECK(hidden(m, b).power == 30 && hidden(m, b).type == 1);
	b.ivs = 0x3FFFFFFF;  // every IV 31
	PT_CHECK(hidden(m, b).power == 70 && hidden(m, b).type == raw(Type::Dark));
	b.ivs = 2u << 25;  // only sp. def's second bit
	PT_CHECK(hidden(m, b).power == 50 && hidden(m, b).type == 1);
	b.ivs = 0x0F0F0F0F;
	PT_CHECK(hidden(mv(0, 0, 35, 0x00), b).power == 35);
}

// Encore (battle-moves.md, Encore): it holds the target to its last move for 3 to 7 counts, and fails at a
// target that has not moved.
void encore() {
	Data d = data();
	constexpr std::uint16_t kEncoreMove = 83;  // not the ROM's number
	d.moves[kEncoreMove] = mv(raw(Effect::Encore), raw(MoveKind::Status), 0, raw(Target::Chosen));
	const auto run = [&](std::uint16_t last) {
		BattleState s = four(20, 10, 19, 9, 0xE7C0);
		s.battlers[0].moves = {kEncoreMove, 0, 0, 0};
		s.battlers[0].pp = {5, 0, 0, 0};
		s.battlers[1].moves = {33, 45, 0, 0};
		s.battlers[1].pp = {35, 35, 0, 0};
		s.used[1] = last;
		s.battlers[2].moves = s.battlers[3].moves = {45, 0, 0, 0};
		auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
		return t ? s : BattleState{};
	};
	const BattleState held = run(45), fresh = run(0);
	PT_CHECK(held.count == 4 && held.encored[1] == 45 && held.encoreSlot[1] == 1);
	PT_CHECK(held.encoreLeft[1] >= kEncoreLeast - 1 && held.encoreLeft[1] <= kEncoreMost - 1);
	PT_CHECK(fresh.count == 4 && fresh.encored[1] == 0);
}

// Self-Destruct (battle-moves.md, Self-Destruct): the user faints and every other battler, the ally too,
// takes a hit; Damp on the field is refused.
void selfdestruct() {
	Data d = data();
	constexpr std::uint16_t kBlastMove = 82;  // not the ROM's number
	d.moves[kBlastMove] = mv(raw(Effect::Selfdestruct), raw(MoveKind::Physical), 200, raw(Target::AllOthers));
	const auto start = [&] {
		BattleState s = four(20, 10, 19, 9, 0x5D17);
		s.battlers[0].moves = {kBlastMove, 0, 0, 0};
		s.battlers[0].pp = {5, 0, 0, 0};
		s.battlers[1].moves = s.battlers[2].moves = s.battlers[3].moves = {45, 0, 0, 0};
		return s;
	};
	BattleState s = start();
	PT_CHECK(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d).has_value());
	PT_CHECK(s.battlers[0].hp == 0 && s.battlers[1].hp < 100 && s.battlers[2].hp < 100 && s.battlers[3].hp < 100);
	BattleState damp = start();
	damp.battlers[3].ability = raw(Ability::Damp);
	PT_CHECK(!step(damp, {.player = {Choice{0, 1}, Choice{0, 1}}}, d).has_value());
}

// Rollout (battle-moves.md, Rollout): the lock for five uses, PP spent on the first only, and the chain's end
// at the fifth.
void rollout() {
	Data d = data();
	constexpr std::uint16_t kRolloutMove = 81;  // not the ROM's number
	d.moves[kRolloutMove] = mv(raw(Effect::Rollout), raw(MoveKind::Physical), 30, raw(Target::Chosen));
	BattleState s = four(20, 10, 19, 9, 0x7011);
	s.battlers[0].moves = {kRolloutMove, 33, 0, 0};
	s.battlers[0].pp = {20, 35, 0, 0};
	s.battlers[1].moves = s.battlers[2].moves = s.battlers[3].moves = {45, 0, 0, 0};
	for (std::uint8_t b : {std::uint8_t{1}, std::uint8_t{3}}) {
		s.battlers[b].hp = s.battlers[b].maxHp = 999;
	}
	for (std::uint8_t use = 1; use <= kRolloutUses; ++use) {
		// Tackle chosen after the first use: the lock takes the slot.
		const std::uint8_t chosen = use == 1 ? 0 : 1;
		PT_CHECK(step(s, {.player = {Choice{chosen, 1}, Choice{0, 1}}}, d).has_value());
		const bool last = use == kRolloutUses;
		PT_CHECK(s.rolls[0] == kRolloutUses - use && ((s.battlers[0].condition & kRollLock) != 0) == !last);
	}
	PT_CHECK(s.battlers[0].pp[0] == 19 && s.battlers[0].pp[1] == 35);
}

// The multi battle's switch-out (battle-doubles.md, Multi battles: the switch-out check): a member that the last move
// used on the battler cannot hurt, and that hurts its user, comes in 1 in 2 times; one that resists it, 1 in 3. The
// battler gives up its action, and goes to the member's place with its HP.
void trainersSwitch() {
	constexpr std::uint8_t kLastType = 11, kUsersType = 12, kMembersType = 13;
	constexpr std::uint16_t kLast = 86, kMembersMove = 85;  // not the ROM's numbers
	constexpr std::uint16_t kNext = 7;                      // the member's species
	constexpr std::uint32_t kSeeds = 128;
	Data d = data();
	d.moves[kLast] = mv(0, raw(MoveKind::Physical), 40, raw(Target::Chosen));
	d.moves[kLast].type = kLastType;
	d.moves[kMembersMove] = mv(0, raw(MoveKind::Physical), 40, raw(Target::Chosen));
	d.moves[kMembersMove].type = raw(Type::Fire);
	struct Case {
		std::uint8_t tenths;
		std::uint32_t odds;
	};
	for (const Case &c : {Case{0, 2}, Case{5, 3}}) {
		d.types.rows = {{kLastType, kMembersType, c.tenths}, {raw(Type::Fire), kUsersType, 20}};
		for (const std::uint8_t who : {std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{3}}) {
			std::uint32_t switched = 0;
			for (std::uint32_t seed = 0; seed < kSeeds; ++seed) {
				BattleState s = four(9, 10, 9, 9, 0x51170000 + seed * 0x1F3D);
				s.multi = true;
				const auto user = static_cast<std::uint8_t>(who - 1);
				s.battlers[user].types = {kUsersType, kUsersType};
				s.aimedLast[who] = kLast;
				s.aimedLastBy[who] = user;
				Battler next = s.battlers[who];
				next.species = kNext;
				next.types = {kMembersType, kMembersType};
				next.moves = {kMembersMove, 0, 0, 0};
				auto &members = who == 1 ? s.reserve : who == 2 ? s.partnerReserve : s.secondReserve;
				auto &places = who == 1 ? s.reserveMember : who == 2 ? s.partnerReserveMember : s.secondReserveMember;
				members[0] = next;
				places[0] = 1;
				(who == 1 ? s.reserves : who == 2 ? s.partnerReserves : s.secondReserves) = 1;
				auto turn = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
				PT_CHECK(turn.has_value());
				if (!turn || !turn->switchedIn[who]) {
					PT_CHECK(turn && s.battlers[who].species != kNext);
					continue;
				}
				++switched;
				PT_CHECK(*turn->switchedIn[who] == 1 && s.battlers[who].species == kNext);
				PT_CHECK(turn->switchOrder == std::vector<std::uint8_t>{who});
				PT_CHECK(members[0].species != kNext && places[0] == 0 && members[0].hp == members[0].maxHp);
				PT_CHECK(std::ranges::none_of(turn->actions, [&](const Action &a) { return a.battler == who; }));
			}
			constexpr std::uint32_t kSlack = 20;
			PT_CHECK(switched + kSlack > kSeeds / c.odds && switched < kSeeds / c.odds + kSlack);
		}
	}
}

// A switch by choice (battle-doubles.md): the member is in before any move, a faster foe's with priority too, so the foes
// hit it and not the one that left; the one that left acts no more, and what holds it refuses the switch.
void switchesByChoice() {
	const Data d = data();
	BattleState s = four(10, 40, 20, 30, 0x55);
	s.battlers[1].moves[0] = s.battlers[3].moves[0] = 98;
	Battler fresh = fighter(5);
	fresh.personality = 0x1234;
	fresh.hp = 150;
	const auto in = [&](std::size_t place) {
		TurnInput input{.player = {Choice{0, 1}, Choice{0, 1}}};
		input.swaps[place] = fresh;
		return input;
	};
	for (const std::size_t place : {std::size_t{0}, std::size_t{1}}) {
		const auto who = static_cast<std::uint8_t>(2 * place);
		bool struck = false;
		for (std::uint32_t seed = 0; seed < 32; ++seed) {
			BattleState t = s;
			t.rng.state = seed;
			const auto turn = step(t, in(place), d);
			PT_CHECK(turn && t.battlers[who].personality == fresh.personality && t.playerReserves == s.playerReserves);
			if (!turn) {
				return;
			}
			std::uint32_t taken = 0;
			for (const Action &a : turn->actions) {
				PT_CHECK(a.battler != who);
				taken += a.target == who ? a.damage : 0;
			}
			struck = struck || taken > 0;
			PT_CHECK(t.battlers[who].hp == fresh.hp - taken);
		}
		PT_CHECK(struck);
	}
	// Both of the player's: the faster goes first (battle_doubles.py, pair-swap-both).
	for (const std::uint16_t second : {std::uint16_t{20}, std::uint16_t{5}}) {
		BattleState t = s;
		t.battlers[2].speed = second;
		TurnInput both = in(0);
		both.swaps[1] = fresh;
		both.swaps[1]->personality = 0x4321;  // another member
		const auto turn = step(t, both, d);
		PT_CHECK(turn && turn->switchOrder == (second == 20 ? std::vector<std::uint8_t>{2, 0} : std::vector<std::uint8_t>{0, 2}));
	}
	// Pursuit's foes strike the one that leaves, wherever they aimed, in the order of their places and once each; the newcomer
	// meets what lies on its side (battle-doubles.md, A switch by choice).
	Data chasing = d;
	constexpr std::uint16_t kChase = 228;
	chasing.moves.resize(std::max<std::size_t>(chasing.moves.size(), kChase + 1u));
	chasing.moves[kChase] = mv(raw(Effect::Pursuit), raw(MoveKind::Physical), 40, raw(Target::Chosen));
	BattleState hunted = s;
	for (const std::uint8_t foe : {std::uint8_t{1}, std::uint8_t{3}}) {
		hunted.battlers[foe].moves = {kChase, 0, 0, 0};
		hunted.battlers[foe].pp = {20, 0, 0, 0};
	}
	hunted.battlers[0].hp = hunted.battlers[0].maxHp = 300;
	hunted.rocks[0] = true;
	const auto chased = step(hunted, in(0), chasing);
	PT_CHECK(chased && chased->actions.size() >= 2 && chased->actions[0].battler == 1 && chased->actions[1].battler == 3);
	if (chased && chased->actions.size() >= 2) {
		const int struck = chased->actions[0].damage + chased->actions[1].damage;
		PT_CHECK(chased->actions[0].target == 0 && chased->actions[1].target == 0 && chased->leftWith[0] == 300 - struck);
		PT_CHECK(std::ranges::count_if(chased->actions, [](const Action &a) { return a.battler % 2 == 1; }) == 2);
		PT_CHECK(hunted.battlers[0].hp < fresh.hp && hunted.battlers[1].pp[0] == 19);
	}
	BattleState dozing = s;  // one asleep does not chase, and keeps its PP
	dozing.battlers[1].moves = {kChase, 0, 0, 0};
	dozing.battlers[1].pp = {20, 0, 0, 0};
	dozing.battlers[1].status = 3;
	const auto slept = step(dozing, in(0), chasing);
	PT_CHECK(slept && dozing.battlers[1].pp[0] == 20 && !slept->leftWith[0]);
	const auto refused = [&](auto change, TurnInput input) {
		BattleState t = s;
		change(t, input);
		const BattleState before = t;
		return !step(t, input, d) && t == before;
	};
	PT_CHECK(refused([](BattleState &t, TurnInput &) { t.battlers[0].moveEffects |= kRooted; }, in(0)));
	PT_CHECK(refused([](BattleState &t, TurnInput &) { t.battlers[0].condition |= kHeld; }, in(0)));
	PT_CHECK(refused([](BattleState &t, TurnInput &) { t.battlers[3].ability = raw(Ability::ShadowTag); }, in(1)));
	const auto pull = [](BattleState &t, TurnInput &) { t.battlers[1].ability = raw(Ability::MagnetPull); };
	const auto steel = [&](BattleState &t, TurnInput &input) {
		pull(t, input);
		t.battlers[0].types = {raw(Type::Steel), raw(Type::Steel)};
	};
	PT_CHECK(!refused(pull, in(0)) && refused(steel, in(0)));
	PT_CHECK(refused([](BattleState &t, TurnInput &) { t.battlers[0].hp = 0; }, in(0)));
	PT_CHECK(refused([](BattleState &, TurnInput &input) { input.swaps[0]->hp = 0; }, in(0)));
	PT_CHECK(refused([](BattleState &t, TurnInput &) { t.multi = true; }, in(1)));  // the partner's
}

// Struggle in a double battle (battle-moves.md, Struggle): a foe with no PP draws nothing as it chooses; the user hits a
// foe drawn as it moves, whatever it chose, and pays a quarter of its maximum HP.
void struggling() {
	Data d = data();
	d.moves.resize(std::max<std::size_t>(d.moves.size(), raw(MoveId::Struggle) + 1u));
	d.moves[raw(MoveId::Struggle)] = mv(raw(Effect::Recoil), raw(MoveKind::Physical), 50, raw(Target::Chosen));
	d.moves[raw(MoveId::Struggle)].accuracy = 0;
	for (const std::uint8_t who : {std::uint8_t{0}, std::uint8_t{1}}) {
		std::set<std::uint8_t> struck;
		for (std::uint32_t seed = 0; seed < 8; ++seed) {
			BattleState s = four(20, 10, 19, 9, 0x57A6 + 0x1F35u * seed);
			s.battlers[who].pp = {};
			if (who == 1) {
				BattleState choosing = s;
				const auto c = chooseEnemy(choosing, 1, d);
				PT_CHECK(c && c->slot == kStruggleSlot && choosing.rng.state == s.rng.state);
			}
			const auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d);
			const auto a = actionBy(t, who);
			PT_CHECK(a && a->move == raw(MoveId::Struggle) && a->hit && a->recoiled == s.battlers[who].maxHp / 4);
			if (a) {
				struck.insert(a->target);
			}
		}
		PT_CHECK((struck == (who == 0 ? std::set<std::uint8_t>{1, 3} : std::set<std::uint8_t>{0, 2})));
		// its cost at its last HP: down as from a hit, its stages with it
		BattleState s = four(20, 10, 19, 9, 0x57A6);
		s.battlers[who].pp = {};
		s.battlers[who].hp = 1;
		s.battlers[who].stages[Speed] = kMaxStage;  // before any hit of the others
		PT_CHECK(step(s, {.player = {Choice{0, 1}, Choice{0, 1}}}, d).has_value());
		PT_CHECK(s.battlers[who].hp == 0 && s.battlers[who].stages[Speed] == kNeutralStage && !s.over);
	}
}

// A move of fixed damage and one of several strikes at a type they cannot touch, in a double battle (battle.md, A type it
// cannot touch): played, with no damage.
void ghostsUntouched() {
	Data d = data();
	d.types.rows.push_back({raw(Type::Normal), raw(Type::Ghost), 0});
	constexpr std::uint16_t kMove = 95;  // not a number of the ROM's
	for (const Effect effect : {Effect::SonicBoom, Effect::MultiHit}) {
		d.moves[kMove] = mv(raw(effect), raw(MoveKind::Physical), 18, raw(Target::Chosen));
		BattleState s = four(20, 10, 19, 9, 0x6057);
		s.battlers[0].moves = {kMove, 0, 0, 0};
		s.battlers[1].types = {raw(Type::Ghost), raw(Type::Ghost)};
		const auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 3}}}, d);
		const auto a = actionBy(t, 0);
		PT_CHECK(a && a->target == 1 && a->damage == 0 && s.battlers[1].hp == s.battlers[1].maxHp);
	}
	// and SonicBoom at the last HP of one it does touch (battle.md, Fixed damage)
	d.moves[kMove] = mv(raw(Effect::SonicBoom), raw(MoveKind::Physical), 1, raw(Target::Chosen));
	BattleState s = four(20, 10, 19, 9, 0x6057);
	s.battlers[0].moves = {kMove, 0, 0, 0};
	s.battlers[1].hp = 11;
	const auto t = step(s, {.player = {Choice{0, 1}, Choice{0, 3}}}, d);
	const auto a = actionBy(t, 0);
	PT_CHECK(a && a->damage == 11 && s.battlers[1].hp == 0 && !s.over);
}

// A move that a substitute keeps off, at a target that is down: one draw picks the other foe, as for any move
// (battle-doubles.md, Double battles).
void keptOffRetargets() {
	Data d = data();
	constexpr std::uint16_t kLook = 94;
	d.moves[kLook] = mv(raw(Effect::MeanLook), raw(MoveKind::Status), 0, raw(Target::Chosen));
	d.moves[kLook].accuracy = 0;
	std::array<int, 2> draws{};
	for (const std::uint8_t chosen : {std::uint8_t{3}, std::uint8_t{1}}) {  // standing, then down
		BattleState s = four(40, 30, 20, 10, 0x51F2);
		s.battlers[1].hp = 0;
		s.battlers[0].moves[0] = kLook;
		Turn turn;
		const sim::Lcg before = s.rng;
		PT_CHECK(act(s, 0, Choice{0, chosen}, d, {0, 2, 3, 1}, turn));
		PT_CHECK(!turn.actions.empty() && turn.actions.back().target == 3);
		draws[chosen == 1] = drawsBetween(before, s.rng);
	}
	PT_CHECK(draws[1] == draws[0] + 1);
}

// Brick Break in a double battle (battle-moves-2.md, Brick Break): it ends both screens of its target's side before the
// damage, so it hits as with none up, and leaves the user's own side's.
void brickBreakDoubles() {
	Data d = data();
	constexpr std::uint16_t kBrick = 93;
	constexpr std::uint8_t kTurnsLeft = 3;
	d.moves[kBrick] = mv(raw(Effect::BrickBreak), raw(MoveKind::Physical), 75, raw(Target::Chosen));
	std::array<std::uint16_t, 2> left{};
	for (const bool up : {false, true}) {
		BattleState s = four(40, 30, 20, 10, 0x51F2);
		s.battlers[3].hp = s.battlers[3].maxHp = 999;
		s.battlers[0].moves[0] = kBrick;
		s.screens[1] = up ? decltype(s.screens)::value_type{kTurnsLeft, kTurnsLeft} : decltype(s.screens)::value_type{};
		s.screens[0] = {kTurnsLeft, 0};
		Turn turn;
		PT_CHECK(act(s, 0, Choice{0, 3}, d, {0, 1, 2, 3}, turn));
		PT_CHECK(s.screens[1] == decltype(s.screens)::value_type{} && s.screens[0][kReflect] == kTurnsLeft);
		left[up] = s.battlers[3].hp;
	}
	PT_CHECK(left[0] == left[1] && left[0] < 999);
}

// Teeter Dance (battle-moves-2.md, Teeter Dance): every other battler is confused, the partner too, but the one with Own Tempo.
void teeterDance() {
	Data d = data();
	constexpr std::uint16_t kTeeter = 92;
	d.moves[kTeeter] = mv(raw(Effect::TeeterDance), raw(MoveKind::Status), 0, raw(Target::AllOthers));
	BattleState s = four(40, 30, 20, 10, 0x51F2);
	s.battlers[0].moves[0] = kTeeter;
	s.battlers[3].ability = raw(Ability::OwnTempo);
	Turn turn;
	PT_CHECK(act(s, 0, Choice{0, 1}, d, {0, 1, 2, 3}, turn));
	const auto confused = [&](std::size_t b) { return (s.battlers[b].condition & kConfusionTurns) != 0; };
	PT_CHECK(!confused(0) && confused(1) && confused(2) && !confused(3));
	PT_CHECK(turn.actions.size() == 3 && turn.actions.back().has == Ailment::Confusion);
}
