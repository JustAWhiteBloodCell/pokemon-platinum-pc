// Move effects on synthetic moves (docs/re/battle.md; battle-moves.md): Magnet Rise to Wrap and Bind,
// among them freeze, Haze, Jump Kick and Pursuit.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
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

// Psywave (battle-moves.md, Psywave): the user's level times 5 to 15, over 10, at least 1.
void psywave() {
	Data d = data();
	d.moves[149] = mv(Effect::Psywave, 1, 1, raw(Type::Psychic), 100);
	std::set<std::uint16_t> seen;
	for (const std::uint8_t level : {std::uint8_t{30}, std::uint8_t{1}}) {
		for (std::uint32_t seed = 0; seed < 20; ++seed) {
			BattleState s = wild(seed);
			s.battlers[0].level = level;
			s.battlers[0].moves = {149, 0, 0, 0};
			s.battlers[0].pp = {15, 0, 0, 0};
			s.battlers[1].hp = s.battlers[1].maxHp = 300;
			s.battlers[1].moves = {45, 0, 0, 0};
			PT_CHECK(step(s, {.enemySlot = 0}, d).has_value());
			const std::uint16_t taken = 300 - s.battlers[1].hp;
			PT_CHECK(level == 1 ? taken == 1 : taken >= 15 && taken <= 45);
			if (level == 30) {
				seen.insert(taken);
			}
		}
	}
	PT_CHECK(seen.size() > 3);
}

// Focus Energy (battle-moves-2.md, Focus Energy): no draw; it sets the user's focus bit and fails when the bit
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

// Poison Gas (battle-moves-2.md, Poison Gas): poisons a target with no status, and not one with a status
// already, nor at a Poison or Steel type or at Immunity (battle.md, What keeps a status off).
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
	PT_CHECK(after(raw(Type::Poison), 0, 0) == 0);
	PT_CHECK(after(raw(Type::Steel), 0, 0) == 0);
	PT_CHECK(after(raw(Type::Normal), raw(Ability::Immunity), 0) == 0);
	PT_CHECK(after(raw(Type::Normal), 0, kBurned) == kBurned);
}

// Fake Out (battle-moves-2.md, Fake Out): it hits on its user's first turn, and fails later.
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
	const std::uint16_t left = s.battlers[1].hp;
	t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && s.battlers[1].hp == left && t->actions.front().outcome == Outcome::Fails);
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

// Perish Song's count at the turn's end (battle-moves.md, Perish Song): 1 off above 0; at 0 the battler faints and
// a single battle's fight ends, whoever comes in next; both at 0 fall together.
void perishFaint() {
	Data d = data();
	const auto marked = [](std::array<std::uint8_t, 4> counts, bool player, bool foe) {
		BattleState s = wild(19);
		s.battlers[0].moves = {45, 0, 0, 0};
		s.battlers[1].moves = {45, 0, 0, 0};
		s.battlers[0].moveEffects |= player ? kPerishing : 0;
		s.battlers[1].moveEffects |= foe ? kPerishing : 0;
		s.perish = counts;
		return s;
	};
	BattleState s = marked({1, 2, 0, 0}, true, true);
	auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && !s.over && s.perish[0] == 0 && s.perish[1] == 1);
	t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && s.over && s.battlers[0].hp == 0 && s.battlers[1].hp > 0 && s.perish[1] == 0);
	BattleState both = marked({0, 0, 0, 0}, true, true);
	BattleState behind = both;  // and with a member left on each side
	behind.kind = Kind::Trainer;
	behind.reserve[0] = behind.playerBench[0] = behind.battlers[1];
	behind.reserve[0].moveEffects = behind.playerBench[0].moveEffects = 0;
	behind.reserves = behind.playerReserves = 1;
	behind.battlers[1].condition |= kHeld;  // or it is switched out
	for (BattleState *down : {&both, &behind}) {
		t = step(*down, {.enemySlot = 0}, d);
		PT_CHECK(t && down->over && down->battlers[0].hp == 0 && down->battlers[1].hp == 0);
	}
	BattleState kept = marked({0, 0, 0, 0}, true, false);
	kept.playerReserves = 1;
	t = step(kept, {.enemySlot = 0}, d);
	PT_CHECK(t && kept.over && kept.battlers[0].hp == 0);
	BattleState foe = marked({0, 0, 0, 0}, false, true);
	foe.kind = Kind::Trainer;
	t = step(foe, {.enemySlot = 0}, d);
	PT_CHECK(t && foe.over && foe.battlers[1].hp == 0);
	BattleState reserved = marked({0, 0, 0, 0}, false, true);
	reserved.kind = Kind::Trainer;
	reserved.reserve[0] = reserved.battlers[1];
	reserved.reserve[0].species = 390;
	reserved.reserve[0].moveEffects = 0;
	reserved.reserveMember[0] = 1;
	reserved.reserves = 1;
	BattleState out = reserved;  // its trainer switches it out, but for one that is held
	t = step(out, {}, d);
	PT_CHECK(t && !out.over && out.battlers[1].species == 390 && out.enemyMember == 1);
	reserved.battlers[1].condition |= kHeld;
	t = step(reserved, {.enemySlot = 0}, d);
	PT_CHECK(t && reserved.over && reserved.battlers[1].hp == 0);
}

// Torment (battle-moves.md, Torment): the mark after the accuracy draw, a second fails, and the move used last is
// barred to the tormented player.
void torment() {
	Data d = data();
	d.moves[259] = mv(Effect::Torment, 2, 0, raw(Type::Dark), 100);
	BattleState s = wild(19);
	s.battlers[0].moves = {259, 45, 0, 0};
	s.battlers[0].pp = {15, 40, 0, 0};
	s.battlers[1].moves = {45, 0, 0, 0};
	auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && (s.battlers[1].condition & kTormented) != 0);
	s.battlers[1].condition &= ~kTormented;  // a tormented wild Pokémon's choice is refused
	s.battlers[0].condition |= kTormented;
	s.used[0] = 259;
	PT_CHECK(!step(s, {.enemySlot = 0}, d));
	PT_CHECK(step(s, {.player = {Choice{.slot = 1}}, .enemySlot = 0}, d).has_value());
}

// The touch as its holder faints (battle.md, Abilities): Static, Flame Body and Poison Point give their status
// all the same, and the battle ends; Cute Charm makes no draw then.
void touchAtFaint() {
	Data d = data();
	d.moves[33].flags = kContact;
	int given = 0;
	constexpr int kSeeds = 60;
	for (std::uint32_t seed = 0; seed < kSeeds; ++seed) {
		std::array<std::uint32_t, 2> after{};  // the generator after Cute Charm's faint and a plain one
		for (const Ability holder : {Ability::Static, Ability::FlameBody, Ability::PoisonPoint, Ability::CuteCharm,
		                             Ability::Overgrow}) {
			BattleState s = wild(seed);
			s.battlers[0].moves = {33, 0, 0, 0};
			s.battlers[0].pp = {35, 0, 0, 0};
			s.battlers[1].moves = {45, 0, 0, 0};
			s.battlers[1].ability = raw(holder);
			s.battlers[1].hp = 1;
			PT_CHECK(step(s, {.enemySlot = 0}, d).has_value());
			PT_CHECK(s.over == (s.battlers[1].hp == 0));  // a miss leaves it standing
			given += s.battlers[0].status != 0 ? 1 : 0;
			if (holder == Ability::CuteCharm || holder == Ability::Overgrow) {
				after[holder == Ability::Overgrow ? 1 : 0] = s.rng.state;
				PT_CHECK((s.battlers[0].condition & kInfatuation) == 0);
			}
		}
		PT_CHECK(after[0] == after[1]);
	}
	PT_CHECK(given > kSeeds * 3 / 6 && given < kSeeds * 3 / 2);
}

// Chlorophyll (battle-moves.md, Sunny Day): its holder's speed is doubled while sun is up, and not under Cloud Nine.
void chlorophyll() {
	const Data d = data();
	const auto firstMover = [&](Weather weather, Ability other) {
		BattleState s = wild(21);
		s.battlers[0].moves = {45, 0, 0, 0};
		s.battlers[1].moves = {45, 0, 0, 0};
		s.battlers[0].speed = 100;
		s.battlers[0].ability = raw(other);
		s.battlers[1].speed = 60;
		s.battlers[1].ability = raw(Ability::Chlorophyll);
		s.weather = weather;
		s.weatherLeft = 5;
		auto t = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t && !t->actions.empty());
		return t && !t->actions.empty() ? t->actions.front().battler : std::uint8_t{0xFF};
	};
	PT_CHECK(firstMover(Weather::Sun, Ability::Overgrow) == 1);
	PT_CHECK(firstMover(Weather::None, Ability::Overgrow) == 0);
	PT_CHECK(firstMover(Weather::Sun, Ability::CloudNine) == 0);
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
	const std::uint16_t whole = rocky.reserve[0].hp, loss = rocky.reserve[0].maxHp / 8;
	PT_CHECK(step(rocky, {.enemySlot = 1}, d) && rocky.arrivals[1].rocks == loss && rocky.battlers[1].hp == whole - loss);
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
		PT_CHECK(r && !r->actions.empty() && (!r->actions[0].hit || r->actions[0].woken == asleep));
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
		const bool stays = frostOf(r, b, plain) == Frost::Stays;
		PT_CHECK(r.state == after(seed, 1) && stays == (Lcg{seed}.next() % 5 != 0) && ((b.status & kFreezeBit) != 0) == stays);
		thawed += !stays;
		Battler w;
		w.status = kFreezeBit;
		Lcg rw{seed};
		PT_CHECK(frostOf(rw, w, wheel) != Frost::Stays && rw.state == after(seed, 1) && w.status == 0);
		Battler awake;
		Lcg none{seed};
		PT_CHECK(frostOf(none, awake, plain) == Frost::None && none.state == seed);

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

// Belly Drum (battle-moves.md, Belly Drum): above half its maximum HP the user loses half for Attack +6; at half or
// at +6 it fails.
void bellyDrum() {
	Data d = data();
	constexpr std::uint16_t kDrum = 118;  // Close Combat's place in the fixture
	d.moves[kDrum] = mv(Effect::BellyDrum, 2, 0, 0, 0);
	d.moves[kDrum].target = raw(Target::User);
	using Row = std::array<std::uint16_t, 4>;  // HP, Attack stage before; HP, Attack stage after
	for (const auto &[hp, stage, hpAfter, stageAfter] : std::array<Row, 3>{{{101, 6, 1, 12}, {100, 6, 100, 6},
	                                                                         {200, 12, 200, 12}}}) {
		BattleState s = wild(4);
		s.battlers[0].moves = {kDrum, 0, 0, 0};
		s.battlers[0].maxHp = 200;
		s.battlers[0].hp = hp;
		s.battlers[0].stages[Attack] = static_cast<std::uint8_t>(stage);
		s.battlers[0].speed = 999;
		s.battlers[1].moves = {45, 0, 0, 0};  // Growl: no HP lost to the wild one
		auto t = step(s, {.enemySlot = 0}, d);
		PT_CHECK(t && s.battlers[0].hp == hpAfter);
		PT_CHECK(s.battlers[0].stages[Attack] == stageAfter || s.battlers[0].stages[Attack] == stageAfter - 1);
	}
}

// Natural Gift (battle-moves.md, Natural Gift): a berry gives its power and type and is used up by the hit; with none
// the move fails and the foe keeps its HP.
void naturalGift() {
	Data d = data();
	constexpr std::uint16_t kGift = 118, kBerry = 168;  // Close Combat's place in the fixture; Razz Berry
	d.moves[kGift] = mv(Effect::NaturalGift, 0, 1, 0, 100);
	d.gifts.assign(kBerry + 1, {});
	d.gifts[kBerry] = {60, 8};  // power 60, Steel
	d.holds.resize(std::max<std::size_t>(d.holds.size(), kBerry + 1));  // no hold effect
	BattleState s = wild(4);
	s.battlers[0].moves = {kGift, 0, 0, 0};
	s.battlers[0].item = kBerry;
	s.battlers[0].speed = 999;
	s.battlers[1].moves = {45, 0, 0, 0};  // Growl: no HP lost to the wild one
	s.battlers[1].hp = s.battlers[1].maxHp = 300;
	PT_CHECK(step(s, {.enemySlot = 0}, d).has_value());
	PT_CHECK(s.battlers[1].hp < 300 && s.battlers[0].item == 0 && s.usedItem[0] == kBerry);
	const std::uint16_t left = s.battlers[1].hp;
	PT_CHECK(step(s, {.enemySlot = 0}, d).has_value());
	PT_CHECK(s.battlers[1].hp == left);
}

// Miracle Eye (battle-moves-2.md, Miracle Eye): the user's move marks its target, with no draw of its own, and the mark
// reads a raised evasion as neutral.
void miracleEye() {
	Data d = data();
	constexpr std::uint16_t kEye = 118;  // Close Combat's place in the fixture
	d.moves[kEye] = mv(Effect::MiracleEye, 2, 0, 0, 0);
	BattleState s = wild(4);
	s.battlers[0].moves = {kEye, 0, 0, 0};
	s.battlers[0].speed = 999;
	s.battlers[1].moves = {45, 0, 0, 0};
	auto t = step(s, {.enemySlot = 0}, d);
	PT_CHECK(t && (s.battlers[1].moveEffects & kMiracleEyed) != 0);
	Battler evasive = s.battlers[1];
	evasive.stages[Evasion] = kMaxStage;
	Move tackle = d.moves[33];
	tackle.accuracy = 100;
	constexpr std::uint16_t kDraw = 90;  // a hit at a neutral stage, a miss at evasion +6
	auto marked = hits(s.battlers[0], evasive, tackle, kDraw, false, false);
	evasive.moveEffects &= ~kMiracleEyed;
	auto plain = hits(s.battlers[0], evasive, tackle, kDraw, false, false);
	PT_CHECK(marked && plain && *marked && !*plain);
}
