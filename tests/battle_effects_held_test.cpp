// What held items do in a battle (docs/re/battle-moves.md, Held items).

#include "battle_effects_test.h"
#include "battle_fixture.h"
#include "rom_fixture.h"
#include "sim/battle/damage.h"
#include "sim/battle/held_acts.h"
#include "sim/battle/turn.h"
#include "sim/battle/turn_internal.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <utility>

using namespace pt;
using namespace pt::test::battle;

namespace {

using enum HoldEffect;
constexpr std::uint16_t kItem = 1, kTheirs = 2;  // the items under test, not the ROM's numbers
constexpr std::uint16_t kSplash = 150, kHit = 33;

// The fixture's data with an item that does `mine` and one that does `theirs`.
Data held(Hold mine, Hold theirs = {}) {
	Data d = data();
	d.holds.assign(3, {0, 0});
	d.holds[kItem] = {raw(mine.effect), mine.parameter};
	d.holds[kTheirs] = {raw(theirs.effect), theirs.parameter};
	d.moves[kSplash] = mv(Effect::Splash, 2, 0, raw(Type::Normal), 0);
	d.moves[kSplash].target = raw(Target::User);
	return d;
}

// Two with 200 HP that do nothing, the player's holding kItem and the wild one kTheirs.
BattleState still(std::uint32_t seed = 3) {
	BattleState s = wild(seed);
	for (Battler &b : s.battlers) {
		b.hp = b.maxHp = 200;
		b.moves = {kSplash, 0, 0, 0};
		b.pp = {20, 0, 0, 0};
		b.ability = 0;
		b.types = {raw(Type::Normal), raw(Type::Normal)};
	}
	s.battlers[0].item = kItem;
	s.battlers[1].item = kTheirs;
	return s;
}

// The items of one or two species, for those and for another; an orb by the move's type too.
void species() {
	constexpr std::uint16_t kPikachu = 25, kFarfetchd = 83, kMarowak = 105, kChansey = 113, kDitto = 132, kClamperl = 366, kLatios = 381,
	                        kDialga = 483;
	constexpr auto fire = raw(Type::Fire), dragon = raw(Type::Dragon), special = raw(MoveKind::Special);
	PT_CHECK(boostedPower({LightBall, 0}, kPikachu, fire, special, 41) == 82 && boostedPower({LightBall, 0}, kDitto, fire, special, 41) == 41);
	PT_CHECK(boostedPower({AdamantOrb, 20}, kDialga, dragon, special, 41) == 49 && boostedPower({AdamantOrb, 20}, kDialga, fire, special, 41) == 41);
	PT_CHECK(boostedPower({AdamantOrb, 20}, kDitto, dragon, special, 41) == 41);
	PT_CHECK(heldAttack({ThickClub, 0}, kMarowak, true, 33) == 66 && heldAttack({ThickClub, 0}, kMarowak, false, 33) == 33);
	PT_CHECK(heldAttack({DeepSeaTooth, 0}, kClamperl, false, 33) == 66 && heldAttack({SoulDew, 0}, kLatios, false, 33) == 49);
	PT_CHECK(heldDefence({SoulDew, 0}, kLatios, false, 33) == 49 && heldDefence({SoulDew, 0}, kLatios, true, 33) == 33);
	PT_CHECK(heldDefence({DeepSeaScale, 0}, kClamperl, false, 33) == 66 && heldDefence({MetalPowder, 0}, kDitto, true, 33) == 66);
	PT_CHECK(heldDefence({MetalPowder, 0}, kPikachu, true, 33) == 33 && heldSpeed({QuickPowder, 0}, kDitto, 15) == 30);
	PT_CHECK(heldCriticalStages({LuckyPunch, 0}, kChansey) == 2 && heldCriticalStages({Stick, 0}, kFarfetchd) == 2);
	PT_CHECK(heldCriticalStages({LuckyPunch, 0}, kFarfetchd) == 0 && heldCriticalStages({ScopeLens, 0}, kDitto) == 1);
}

// What lasts longer or heals more: a rock for its own weather alone.
void longer() {
	PT_CHECK(screenTurns({LightClay, 3}) == 8 && screenTurns({HeatRock, 3}) == 5 && screenTurns({LightClay, 200}) == 8);
	PT_CHECK(weatherTurns({HeatRock, 3}, Weather::Sun) == 8 && weatherTurns({HeatRock, 3}, Weather::Rain) == 5);
	PT_CHECK(rootedHeal({BigRoot, 30}, 7) == 9 && rootedHeal({}, 7) == 7);
}

void powers() {
	const Hold charcoal{BoostFire, 20};
	PT_CHECK(boostedPower(charcoal, 0, raw(Type::Fire), raw(MoveKind::Special), 41) == 49);
	PT_CHECK(boostedPower(charcoal, 0, raw(Type::Water), raw(MoveKind::Special), 41) == 41);
	PT_CHECK(boostedPower({MuscleBand, 10}, 0, raw(Type::Fire), raw(MoveKind::Physical), 41) == 45);
	PT_CHECK(boostedPower({MuscleBand, 10}, 0, raw(Type::Fire), raw(MoveKind::Special), 41) == 41);
	PT_CHECK(boostedPower({WiseGlasses, 10}, 0, raw(Type::Fire), raw(MoveKind::Special), 41) == 45);
	PT_CHECK(heldAttack({ChoiceBand, 0}, 0, true, 33) == 49 && heldAttack({ChoiceBand, 0}, 0, false, 33) == 33);
	PT_CHECK(heldAttack({ChoiceSpecs, 0}, 0, false, 33) == 49);
	PT_CHECK(heldSpeed({ChoiceScarf, 0}, 0, 15) == 22 && heldSpeed({MachoBrace, 0}, 0, 15) == 7 && heldSpeed(charcoal, 0, 15) == 15);
	PT_CHECK(goesFirst({}, {QuickClaw, 20}, 65530) && !goesFirst({}, {QuickClaw, 20}, 65531) && !goesFirst({}, charcoal, 0));
	// Klutz and Embargo leave the item without effect.
	const Data d = held(charcoal);
	BattleState s = still();
	PT_CHECK(heldBy(s.battlers[0], d.holds).effect == BoostFire);
	s.battlers[0].ability = kKlutz;
	PT_CHECK(heldBy(s.battlers[0], d.holds).effect == None);
	s.battlers[0].ability = 0;
	s.battlers[0].counters = kEmbargoTurns;
	PT_CHECK(heldBy(s.battlers[0], d.holds).effect == None);
	s.battlers[0].item = 999;  // past the table
	PT_CHECK(heldBy(s.battlers[0], d.holds).effect == None);
}

// The HP, status and item the player's battler has after a turn in which neither does anything.
void turnsEnd() {
	struct Row {
		Hold hold;
		std::uint16_t hp, after;
		std::uint32_t status = 0;
		std::uint8_t type = raw(Type::Normal), ability = 0;
	};
	for (const Row &row : {Row{{Leftovers, 10}, 100, 112}, Row{{Leftovers, 10}, 195, 200}, Row{{Leftovers, 10}, 100, 100, 0, raw(Type::Normal), kKlutz},
	                       Row{{BlackSludge, 16}, 100, 75}, Row{{BlackSludge, 16}, 100, 112, 0, raw(Type::Poison)},
	                       Row{{BlackSludge, 16}, 100, 100, 0, raw(Type::Normal), raw(Ability::MagicGuard)}, Row{{StickyBarb, 8}, 100, 75},
	                       Row{{ToxicOrb, 0}, 200, 200, kBadlyPoisoned}, Row{{ToxicOrb, 0}, 200, 200, 0, raw(Type::Steel)},
	                       Row{{FlameOrb, 0}, 200, 200, kBurned}, Row{{FlameOrb, 0}, 200, 200, 0, raw(Type::Normal), raw(Ability::WaterVeil)}}) {
		const Data d = held(row.hold);
		BattleState s = still();
		Battler &b = s.battlers[0];
		b.hp = row.hp;
		b.types = {row.type, row.type};
		b.ability = row.ability;
		const auto t = step(s, {}, d);
		if (!t) {
			std::printf("battle_effects_held_test: %s\n", t.error().message.c_str());
		}
		PT_CHECK(t && b.hp == row.after && b.status == row.status && b.item == kItem);
	}
	const Data d = held({FlameOrb, 0});
	BattleState s = still();
	s.safeguard[0] = 3;
	PT_CHECK(step(s, {}, d) && s.battlers[0].status == 0);
}

void berries() {
	struct Row {
		Hold hold;
		std::uint16_t hp, after;
		Stage stage;
		std::uint8_t now;
		bool eaten;
	};
	for (const Row &row : {Row{{RaiseAttack, 4}, 50, 50, Attack, 7, true}, Row{{RaiseAttack, 4}, 51, 51, Attack, 6, false},
	                       Row{{RaiseSpeed, 4}, 50, 50, Speed, 7, true}, Row{{HealDry, 8}, 100, 125, Attack, 6, true},
	                       Row{{HealDry, 8}, 101, 101, Attack, 6, false}}) {
		const Data d = held(row.hold);
		BattleState s = still();
		s.battlers[0].hp = row.hp;
		const auto t = step(s, {}, d);
		PT_CHECK(t && s.battlers[0].hp == row.after && s.battlers[0].stages[row.stage] == row.now);
		PT_CHECK((s.battlers[0].item == 0) == row.eaten && s.usedItem[0] == (row.eaten ? kItem : 0));
	}
	// A nature that lowers Speed dislikes the sweet berry: it heals and confuses.
	BattleState s = still();
	s.battlers[0].hp = 100;
	s.battlers[0].personality = 2;
	PT_CHECK(step(s, {}, held({HealSweet, 8})) && s.battlers[0].hp == 125 && (s.battlers[0].condition & kConfusionTurns) != 0);
	// White Herb lifts what is lowered and leaves what is raised; the PP berry fills an empty move.
	s = still();
	s.battlers[0].stages[Attack] = 4;
	s.battlers[0].stages[Defence] = 8;
	PT_CHECK(step(s, {}, held({WhiteHerb, 0})) && s.battlers[0].stages[Attack] == 6 && s.battlers[0].stages[Defence] == 8 && s.battlers[0].item == 0);
	s = still();
	s.battlers[0].pp[0] = 1;
	Data d = held({RestorePp, 10});
	d.moves[kSplash].pp = 40;
	PT_CHECK(step(s, {}, d) && s.battlers[0].pp[0] == 10 && s.battlers[0].item == 0);
	// The berry that raises any stat leaves out one that is at its highest.
	d = held({RaiseAny, 4});
	for (std::uint32_t seed = 0; seed < 20; ++seed) {
		s = still(seed);
		s.battlers[0].hp = 50;
		s.battlers[0].stages = {6, 12, 12, 12, 11, 12, 6, 6};
		PT_CHECK(step(s, {}, d) && s.battlers[0].stages[SpAttack] == 12);
	}
}

// A hit by the player's Tackle with each side's item: the action and both battlers after it.
struct Struck {
	BattleState state;
	Turn turn;
};
Struck struck(const Data &d, BattleState s) {
	s.battlers[0].moves[0] = kHit;
	s.battlers[0].attack = 60;
	Turn turn;
	PT_CHECK(act(s, 0, Choice{0, 1}, d, {0, 1, 2, 3}, turn).has_value());
	PT_CHECK(afterMove(s, 0, 0, d, turn).has_value());
	return {s, turn};
}

void hitsWith() {
	const auto plain = struck(held({}), still());
	const std::uint16_t dealt = plain.turn.actions.front().damage;
	PT_CHECK(dealt > 8);
	// Life Orb costs a tenth, Shell Bell gives an eighth of the damage.
	const auto orb = struck(held({LifeOrb, 30}), still());
	PT_CHECK(orb.turn.actions.front().damage > dealt && orb.state.battlers[0].hp == 180);
	BattleState hurt = still();
	hurt.battlers[0].hp = 100;
	const auto bell = struck(held({ShellBell, 8}), hurt);
	PT_CHECK(bell.state.battlers[0].hp == 100 + dealt / 8);
	// The berry against Normal moves halves one hit.
	const auto berry = struck(held({}, {ResistNormal, 0}), still());
	PT_CHECK(berry.turn.actions.front().damage == dealt / 2 && berry.state.battlers[1].item == 0);
	// One against another type is kept.
	PT_CHECK(struck(held({}, {ResistFire, 0}), still()).state.battlers[1].item == kTheirs);
	// Focus Sash holds from full HP, once; a holder that is hurt falls.
	BattleState frail = still();
	frail.battlers[1].hp = frail.battlers[1].maxHp = 3;
	const auto sash = struck(held({}, {FocusSash, 0}), frail);
	PT_CHECK(sash.state.battlers[1].hp == 1 && sash.state.battlers[1].item == 0);
	frail.battlers[1].maxHp = 9;
	PT_CHECK(struck(held({}, {FocusSash, 0}), frail).state.battlers[1].hp == 0);
	// Focus Band holds by its draw, and stays.
	const auto band = struck(held({}, {FocusBand, 100}), frail);
	PT_CHECK(band.state.battlers[1].hp == 1 && band.state.battlers[1].item == kTheirs);
	// King's Rock: only a move with the flag can make its target flinch.
	Data d = held({KingsRock, 100});
	PT_CHECK(!struck(d, still()).turn.flinched[1]);
	d.moves[kHit].flags |= 0x20;
	PT_CHECK(struck(d, still()).turn.flinched[1]);
}

// The berries of a battler that is hurt: Enigma Berry heals a quarter after a super effective hit, and Jaboca and Rowap Berry cost
// the user an eighth after a hit of their sort, as the holder falls too.
void struckBerries() {
	struct Row {
		Hold hold;
		MoveKind kind;
		std::uint8_t type;      // the move's: the fixture's chart has Normal alone super effective at the holder
		std::uint16_t theirs;   // the holder's HP before the hit
		std::uint16_t mine;     // the user's HP after it
		std::uint8_t ability;
		bool eaten;
	};
	constexpr auto water = raw(Type::Water), normal = raw(Type::Normal);
	for (const Row &row : {Row{{Enigma, 4}, MoveKind::Physical, normal, 150, 200, 0, true}, Row{{Enigma, 4}, MoveKind::Physical, water, 150, 200, 0, false},
	                       Row{{Enigma, 4}, MoveKind::Physical, normal, 1, 200, 0, false}, Row{{Jaboca, 8}, MoveKind::Physical, normal, 200, 175, 0, true},
	                       Row{{Jaboca, 8}, MoveKind::Physical, normal, 1, 175, 0, true}, Row{{Jaboca, 8}, MoveKind::Special, normal, 200, 200, 0, false},
	                       Row{{Rowap, 8}, MoveKind::Special, normal, 200, 175, 0, true}, Row{{Rowap, 8}, MoveKind::Physical, normal, 200, 200, 0, false},
	                       Row{{Jaboca, 8}, MoveKind::Physical, normal, 200, 200, raw(Ability::MagicGuard), false}}) {
		Data d = held({}, row.hold);
		d.moves[kHit].type = row.type;
		d.moves[kHit].kind = raw(row.kind);
		BattleState s = still();
		s.battlers[0].ability = row.ability;
		s.battlers[0].spAttack = 60;
		s.battlers[1].types = {raw(Type::Bug), raw(Type::Bug)};
		s.battlers[1].hp = row.theirs;
		const Struck hit = struck(d, s);
		const std::uint32_t left = row.theirs - std::min<std::uint32_t>(row.theirs, hit.turn.actions.front().damage);
		const std::uint32_t healed = row.eaten && row.hold.effect == Enigma ? 50 : 0;
		if (hit.state.battlers[0].hp != row.mine || hit.state.battlers[1].hp != left + healed) {
			std::printf("battle_effects_held_test: hold %d: %d and %d for %d and %d\n", static_cast<int>(row.hold.effect), hit.state.battlers[0].hp,
			            hit.state.battlers[1].hp, row.mine, static_cast<int>(left + healed));
		}
		PT_CHECK(hit.state.battlers[0].hp == row.mine && (hit.state.battlers[1].item == 0) == row.eaten && hit.state.battlers[1].hp == left + healed);
	}
}

// Who moves first: a Lagging Tail holder last, unless both hold one; a Custap Berry its holder once, at a quarter of its HP or at half
// with Gluttony.
void ordered() {
	struct Row {
		Hold mine, theirs;
		std::uint16_t speed, hp;
		std::uint8_t ability, first;
		bool eaten;
	};
	constexpr auto gluttony = raw(Ability::Gluttony);
	for (const Row &row : {Row{{LaggingTail, 0}, {}, 200, 200, 0, 1, false}, Row{{LaggingTail, 0}, {}, 200, 200, kKlutz, 0, false},
	                       Row{{LaggingTail, 0}, {LaggingTail, 0}, 200, 200, 0, 1, false}, Row{{LaggingTail, 0}, {LaggingTail, 0}, 5, 200, 0, 0, false},
	                       Row{{}, {}, 200, 200, raw(Ability::Stall), 1, false}, Row{{}, {LaggingTail, 0}, 5, 200, raw(Ability::Stall), 0, false},
	                       Row{{Custap, 4}, {}, 5, 50, 0, 0, true}, Row{{Custap, 4}, {}, 5, 51, 0, 1, false},
	                       Row{{Custap, 4}, {}, 5, 100, gluttony, 0, true}, Row{{Custap, 4}, {}, 5, 101, gluttony, 1, false}}) {
		const Data d = held(row.mine, row.theirs);
		BattleState s = still();
		s.battlers[0].speed = row.speed;
		s.battlers[1].speed = 50;
		s.battlers[0].hp = row.hp;
		s.battlers[0].ability = row.ability;
		const auto t = step(s, {}, d);
		PT_CHECK(t && !t->actions.empty() && t->actions.front().battler == row.first && (s.battlers[0].item == 0) == row.eaten);
	}
}

// A Metronome gives a tenth more for each use in a row, up to twice the damage; another move starts again.
void usedAgain() {
	const Hold metronome{Metronome, 10};
	Battler b;
	for (const std::uint64_t damage : {100u, 110u, 120u}) {
		PT_CHECK(againDamage(b, metronome, 100) == damage);
		countAgain(b, metronome, kHit, kHit);
	}
	for (int i = 0; i < 20; ++i) {
		countAgain(b, metronome, kHit, kHit);
	}
	PT_CHECK(againDamage(b, metronome, 100) == 200 && againDamage(b, {}, 100) == 100);
	countAgain(b, metronome, kHit, kSplash);
	PT_CHECK(againDamage(b, metronome, 100) == 100 && (b.counters & kAgainTimes) == 0);
}

// Micle Berry marks its holder's next move, and a Mental Herb ends an infatuation.
void readied() {
	Data d = held({Micle, 4});
	BattleState s = still();
	s.battlers[0].hp = 50;
	PT_CHECK(step(s, {}, d).has_value() && s.battlers[0].item == 0 && (s.battlers[0].counters & kAimed) != 0);
	PT_CHECK(step(s, {}, d).has_value() && (s.battlers[0].counters & kAimed) != 0);  // Splash has no accuracy to test
	s.battlers[0].moves[0] = kHit;
	PT_CHECK(step(s, {}, d).has_value() && (s.battlers[0].counters & kAimed) == 0);
	d = held({MentalHerb, 0});
	s = still();
	s.battlers[0].condition = kInfatuatedBy << 1;
	PT_CHECK(step(s, {}, d).has_value() && s.battlers[0].item == 0 && (s.battlers[0].condition & kInfatuation) == 0);
}

// What lets its holder leave: a Smoke Ball by a run, a Shed Shell by a switch.
void leaves() {
	BattleState s = still();
	s.battlers[0].condition = kHeld;
	PT_CHECK(!staysIn(s, 0, held({ShedShell, 0})) && staysIn(s, 0, held({SmokeBall, 0})) && moveBars(s, 0, held({ShedShell, 0})).frees == ShedShell);
	s.battlers[0].speed = 5;
	s.battlers[1].speed = 50;
	BattleState out = s;
	PT_CHECK(getsAway(out, held({SmokeBall, 0})) && !admittedRun(s, held({ShedShell, 0})) && admittedRun(s, held({SmokeBall, 0})));
}

void firstByClaw() {
	const Data d = held({QuickClaw, 20});
	for (const std::uint16_t draw : {std::uint16_t{5}, std::uint16_t{6}}) {
		BattleState s = still();
		s.battlers[0].moves[0] = s.battlers[1].moves[0] = kHit;
		s.battlers[0].speed = 5;
		s.battlers[1].speed = 50;
		s.claw = {draw, 0, 0, 0};
		const auto t = step(s, {}, d);
		const bool first = draw == 5;
		PT_CHECK(t && !t->actions.empty() && t->actions.front().battler == (first ? 0 : 1));
		PT_CHECK(t && std::ranges::any_of(t->halts, [](const Halt &h) { return h.held.kind == HeldNote::Kind::GoesFirst && h.held.item == kItem; }) == first);
		PT_CHECK(s.claw != (std::array<std::uint16_t, 4>{draw, 0, 0, 0}));  // the next turn reads this turn's draws
	}
}

// A Choice item holds its holder to a move it ended with the item, and bars the others with their own reason.
void choiceLock() {
	constexpr std::uint16_t kTrick = 130;
	Data d = held({ChoiceBand, 0}, {Leftovers, 10});
	d.moves[kTrick] = mv(Effect::Trick, 2, 0, raw(Type::Psychic), 100);
	struct Row {
		std::uint16_t mine, theirs, move;
		std::uint8_t ability;
		bool held;
	};
	for (const Row &row : {Row{kItem, 0, kHit, 0, true}, Row{kTheirs, 0, kHit, 0, false}, Row{kItem, 0, kHit, kKlutz, false},
	                       Row{kTheirs, kItem, kTrick, 0, true}, Row{kItem, kTheirs, kTrick, 0, false}}) {
		BattleState s = still();
		s.battlers[0].moves = {row.move, kSplash, 0, 0};
		s.battlers[0].pp = {20, 20, 0, 0};
		s.battlers[0].ability = row.ability;
		s.battlers[0].item = row.mine;
		s.battlers[1].item = row.theirs;
		PT_CHECK(!moveBars(s, 0, d).of[1]);
		PT_CHECK(step(s, {}, d).has_value());
		const MoveBars bars = moveBars(s, 0, d);
		PT_CHECK(!bars.of[0] && (bars.of[1] == MoveBar::Choice) == row.held && bars.only == (row.held ? row.move : 0));
		PT_CHECK(step(s, {.player = {Choice{1, 1}}}, d).has_value() == !row.held);
		const auto back = load(save(s));
		PT_CHECK(back && back->chosen == s.chosen && back->claw == s.claw);
		// With no PP left for it, no move is left.
		if (row.held) {
			s.battlers[0].pp[0] = 0;
			PT_CHECK(moveBars(s, 0, d).none);
		}
	}
	// Given the item after its move, it is free.
	BattleState s = still();
	s.battlers[0].moves = {kHit, kSplash, 0, 0};
	s.battlers[0].pp = {20, 20, 0, 0};
	s.battlers[0].item = 0;
	PT_CHECK(step(s, {}, d).has_value());
	s.battlers[0].item = kItem;
	PT_CHECK(!moveBars(s, 0, d).of[1]);
}

// Knock Off takes the target's item, for the battle, but for one Sticky Hold keeps; then the loser takes none by Trick.
void knockedOff() {
	constexpr std::uint16_t kSwap = 151;
	Data d = held({Leftovers, 0});
	d.moves[kHit] = mv(Effect::KnockOff, 0, 20, raw(Type::Dark), 100);
	d.moves[kSwap] = mv(Effect::Trick, 2, 0, raw(Type::Psychic), 100);
	BattleState s = still();
	s.battlers[1].moves[0] = kHit;
	auto t = step(s, {}, d);
	PT_CHECK(t && s.battlers[0].item == 0 && s.battlers[1].item == kTheirs && s.usedItem[0] == 0 && s.knocked[0] == 1);
	const auto back = load(save(s));
	PT_CHECK(back && *back == s);
	s.battlers[0].moves[0] = kSwap;
	PT_CHECK(step(s, {}, d).has_value() && s.battlers[0].item == 0 && s.battlers[1].item == kTheirs);
	BattleState kept = still();
	kept.battlers[1].moves[0] = kHit;
	kept.battlers[0].ability = raw(Ability::StickyHold);
	t = step(kept, {}, d);
	PT_CHECK(t && kept.battlers[0].item == kItem && kept.knocked[0] == 0);
	PT_CHECK(t && std::ranges::any_of(t->actions, [](const Action &a) { return a.taken && a.taken->kept; }));
}

// Bug Bite eats a berry, at any HP of the user's, and no other item.
void bitten() {
	struct Row {
		std::uint16_t item;
		Hold hold;
		std::uint16_t hp;      // the user's, as it bites
		std::uint32_t status;
		std::uint16_t after;   // its HP
		bool eaten;
	};
	constexpr std::uint16_t kSitrus = 158, kOran = 155, kCheri = 149, kOcca = 184, kOther = 2;
	const std::array rows{
		Row{kSitrus, {HealShare, 25}, 150, 0, 200, true}, Row{kSitrus, {HealShare, 25}, 120, 0, 170, true}, Row{kOran, {HealFlat, 10}, 120, 0, 130, true},
		Row{kOran, {HealFlat, 10}, 200, 0, 200, true},    Row{kCheri, {CureParalysis, 0}, 120, kBurned, 95, true},
		Row{kOcca, {ResistFire, 0}, 120, 0, 120, true},   Row{kOther, {Leftovers, 0}, 120, 0, 120, false},
	};
	for (const Row &row : rows) {
		Data d = held({});
		d.holds.resize(kLastBerry + 1u);
		d.holds[row.item] = {raw(row.hold.effect), row.hold.parameter};
		d.moves[kHit] = mv(Effect::BugBite, 0, 10, raw(Type::Bug), 100);
		BattleState s = still();
		s.battlers[0].moves[0] = kHit;
		s.battlers[0].hp = row.hp;
		s.battlers[0].status = row.status;
		s.battlers[1].item = row.item;
		const auto t = step(s, {}, d);
		PT_CHECK(t && s.battlers[0].hp == row.after && (s.battlers[1].item == 0) == row.eaten && s.knocked[1] == 0);
	}
}

// The draws of a turn in which the player's Life Orb fells it, from `s`.
std::uint32_t drawsOf(BattleState s, const Data &d) {
	Lcg from = s.rng;
	PT_CHECK(step(s, {}, d).has_value() && s.battlers[0].hp == 0);
	std::uint32_t n = 0;
	for (; from != s.rng && n < 99; ++n) {
		from.next();
	}
	return n;
}

// The holder moves first and falls to its Life Orb: with no other member the battle ends with nothing more drawn (10 draws, as
// recorded).
void orbFells() {
	const Data d = held({LifeOrb, 30});
	BattleState s = still();
	s.battlers[0].moves[0] = kHit;
	s.battlers[0].hp = 15;
	s.battlers[0].speed = 200;
	s.battlers[1].speed = 8;
	PT_CHECK(drawsOf(s, d) == 10);
}

}  // namespace

void heldItems() {
	choiceLock();
	powers();
	species();
	longer();
	turnsEnd();
	berries();
	hitsWith();
	firstByClaw();
	struckBerries();
	ordered();
	usedAgain();
	readied();
	leaves();
	knockedOff();
	bitten();
	orbFells();
}
