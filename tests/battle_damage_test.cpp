// Damage with stages and critical hits on synthetic moves, as the harness measured them (docs/re/battle.md).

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
	// A screen after the formula's 23, before the 2 added: a half, or 2/3; a critical hit skips it
	// (battle-moves.md, Reflect and Light Screen).
	auto half = damage(a, t, d.moves[33], d.types, false, 100, false, Screened::Half);
	auto twoThirds = damage(a, t, d.moves[33], d.types, false, 100, false, Screened::TwoThirds);
	auto critical = damage(a, t, d.moves[33], d.types, true, 100, false, Screened::Half);
	PT_CHECK(half && *half == 23 / 2 + 2 && twoThirds && *twoThirds == 23 * 2 / 3 + 2 && critical && *critical == 50);
	PT_CHECK(!damage(a, t, d.moves[43], d.types, false, 100));
	PT_CHECK(!damage(a, t, d.moves[33], d.types, false, 84));
}

// Dry Skin (battle.md, Abilities): a Fire move's power × 125 / 100 at its holder, as a move of that power would be;
// Mold Breaker ignores it; a Water move at it, and Technician beside it, are refused.
void drySkin() {
	const Data d = data();
	Battler a = measured(), t = measured();
	t.types = {0, 0};
	Move fire = d.moves[52];
	fire.type = raw(Type::Fire);
	fire.power = 40;
	Move stronger = fire;
	stronger.power = 50;
	Battler dry = t;
	dry.ability = raw(Ability::DrySkin);
	auto hit = damage(a, dry, fire, d.types, false, 100);
	auto plain = damage(a, t, fire, d.types, false, 100);
	auto fifty = damage(a, t, stronger, d.types, false, 100);
	PT_CHECK(hit && fifty && plain && *hit == *fifty && *hit > *plain);
	Battler breaker = a;
	breaker.ability = raw(Ability::MoldBreaker);
	auto broken = damage(breaker, dry, fire, d.types, false, 100);
	auto unbroken = damage(breaker, t, fire, d.types, false, 100);
	PT_CHECK(broken && unbroken && *broken == *unbroken);
	Move water = fire;
	water.type = raw(Type::Water);
	PT_CHECK(!damage(a, dry, water, d.types, false, 100) && damage(breaker, dry, water, d.types, false, 100));
	Battler technician = a;
	technician.ability = raw(Ability::Technician);
	PT_CHECK(!damage(technician, dry, fire, d.types, false, 100));
}

// Dry Skin in whole turns (battle.md, Abilities; tools/harness/battle_dryskin.py): in rain its holder heals an eighth
// of its maximum HP at the turn's end, in sun it loses one; a Water move with power at it heals a quarter and deals
// nothing.
void drySkinTurns() {
	Data d = data();
	const auto played = [&](Weather w, bool dry, std::uint16_t move) {
		BattleState s = wild(0x2468ACE1);
		s.weather = w;
		s.weatherLeft = 5;
		s.battlers[0].moves = {move, 0, 0, 0};
		s.battlers[0].pp = {35, 0, 0, 0};
		s.battlers[1].moves = {45, 0, 0, 0};
		s.battlers[1].pp = {35, 0, 0, 0};
		s.battlers[1].hp = 8;
		s.battlers[1].ability = dry ? raw(Ability::DrySkin) : 0;
		auto t = step(s, {}, d);
		return t ? int(s.battlers[1].hp) : -1;
	};
	const std::uint16_t growl = 45, tackle = 33;
	PT_CHECK(played(Weather::Rain, true, growl) == 8 + 16 / 8 && played(Weather::Rain, false, growl) == 8);
	PT_CHECK(played(Weather::Sun, true, growl) == 8 - 16 / 8 && played(Weather::Sun, false, growl) == 8);
	constexpr std::uint16_t kWaterMove = 99;  // not the ROM's number
	d.moves[kWaterMove] = d.moves[tackle];
	d.moves[kWaterMove].type = raw(Type::Water);
	d.moves[kWaterMove].accuracy = 100;
	const int absorbed = played(Weather::None, true, kWaterMove), hurt = played(Weather::None, false, kWaterMove);
	PT_CHECK(absorbed == 8 + 16 / 4 && hurt < 8);
}

}  // namespace

// Technician, Simple and Unaware (battle.md, Abilities), on synthetic moves.
void abilityStages() {
	const Data d = data();
	// Technician (battle.md, Abilities): a move of power 60 or less deals what one of 3/2 the power deals;
	// above 60, and Struggle's typeless hit, it does nothing.
	{
		Battler tech = measured();
		tech.ability = raw(Ability::Technician);
		const Battler plain = measured();
		const auto dealt = [&](const Battler &by, std::uint8_t power, Type type) {
			const Move m = mv(Effect::PlainDamage, 1, power, raw(type), 100);
			const auto hurt = damage(by, plain, m, d.types, false, kRandomTop);
			return hurt ? int{*hurt} : -1;
		};
		PT_CHECK(dealt(tech, 40, Type::Normal) == dealt(plain, 60, Type::Normal));
		PT_CHECK(dealt(tech, 60, Type::Normal) == dealt(plain, 90, Type::Normal));
		PT_CHECK(dealt(tech, 61, Type::Normal) == dealt(plain, 61, Type::Normal));
		PT_CHECK(dealt(tech, 50, Type::Typeless) == dealt(plain, 50, Type::Typeless));
	}
	// Simple and Unaware (battle.md, Abilities): Simple's +1 Attack deals what +2 deals; the defender's Unaware
	// sets the attacker's Attack stage neutral, after Simple, unless the attacker has Mold Breaker; the
	// attacker's Unaware sets the defender's Defence stage neutral.
	{
		const Battler plain = measured();
		const auto staged = [&](Ability a, std::uint8_t stage, std::uint8_t at) {
			Battler b = plain;
			b.ability = raw(a);
			b.stages[at] = stage;
			return b;
		};
		const Move m = mv(Effect::PlainDamage, 1, 40, raw(Type::Normal), 100);
		const auto dealt = [&](const Battler &by, const Battler &at) {
			const auto hurt = damage(by, at, m, d.types, false, kRandomTop);
			return hurt ? int{*hurt} : -1;
		};
		const Battler unaware = staged(Ability::Unaware, kNeutralStage, Attack);
		PT_CHECK(dealt(staged(Ability::Simple, 7, Attack), plain) == dealt(staged(Ability::Overgrow, 8, Attack), plain));
		PT_CHECK(dealt(staged(Ability::Simple, 7, Attack), unaware) == dealt(plain, unaware));
		PT_CHECK(dealt(staged(Ability::MoldBreaker, 8, Attack), unaware) ==
		         dealt(staged(Ability::Overgrow, 8, Attack), plain));
		PT_CHECK(dealt(unaware, staged(Ability::Overgrow, 12, Defence)) == dealt(unaware, plain));
	}
}

// Low Kick and Grass Knot (battle-moves.md, Low Kick and Grass Knot): the first row whose limit is at least
// the weight.
void weights() {
	PT_CHECK(powerByWeight(0) == 20 && powerByWeight(100) == 20 && powerByWeight(101) == 40);
	PT_CHECK(powerByWeight(500) == 60 && powerByWeight(1000) == 80 && powerByWeight(2000) == 100);
	PT_CHECK(powerByWeight(2001) == kHeaviestPower && powerByWeight(9999) == kHeaviestPower);
}

// Compound Eyes (battle.md, Abilities): a 70-accuracy move's chance is 91 in 100.
void compoundEyes() {
	Battler eyes = measured();
	eyes.ability = raw(Ability::CompoundEyes);
	const Battler plain = measured();
	const Move m = mv(Effect::PlainDamage, 1, 40, raw(Type::Normal), 70);
	int landed = 0;
	for (std::uint16_t draw = 0; draw < 100; ++draw) {
		landed += hits(eyes, plain, m, draw, false, false).value_or(false) ? 1 : 0;
	}
	PT_CHECK(landed == 91);
	PT_CHECK(!hits(eyes, plain, m, 0, true, false).has_value());  // under Gravity: refused
}

int main() {
	damageAndStages();
	compoundEyes();
	drySkin();
	drySkinTurns();
	abilityStages();
	weights();
	return test::finish("battle_damage_test");
}
