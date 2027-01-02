// What the islands past the League meet (docs/re/battle-moves-4.md, Spikes; battle.md, Abilities): Spikes, Color Change, Tinted Lens.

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

constexpr std::uint16_t kSplash = 150, kHit = 33, kSpikes = raw(MoveId::Spikes), kStruggle = raw(MoveId::Struggle);
constexpr std::uint16_t kFull = 240;  // whole eighths, sixths and quarters

Data plain() {
	Data d = data();
	d.moves[kSplash] = mv(Effect::Splash, 2, 0, raw(Type::Normal), 0);
	d.moves[kSplash].target = raw(Target::User);
	d.moves[kSpikes] = mv(Effect::Spikes, 2, 0, raw(Type::Ground), 0);
	d.moves[kSpikes].target = raw(Target::FoeSide);
	return d;
}

// A trainer's battle of two with no ability; the player's has `move` and is the faster, the other does nothing.
BattleState two(std::uint16_t move) {
	BattleState s = wild(3);
	s.kind = Kind::Trainer;
	for (Battler &b : s.battlers) {
		b.hp = b.maxHp = kFull;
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

Result<Turn> go(BattleState &s, const Data &d, std::optional<Battler> in = {}) {
	auto t = step(s, {.enemySlot = 0, .switchTo = in}, d);
	if (!t) {
		std::printf("battle_effects_isles_test: %s\n", t.error().message.c_str());
	}
	return t;
}

// Three layers go on and a fourth use fails, with a draw less.
void laysThree() {
	const Data d = plain();
	BattleState s = two(kSpikes);
	for (std::uint8_t layers = 1; layers <= kSpikesMost; ++layers) {
		const auto t = go(s, d);
		PT_CHECK(t && t->actions.front().hit && s.spikes[1] == layers && s.spikes[0] == 0);
	}
	const auto t = go(s, d);
	PT_CHECK(t && !t->actions.front().hit && s.spikes[1] == kSpikesMost);
	PT_CHECK(load(save(s)) == s);
	s.spikes[1] = kSpikesMost + 1;
	PT_CHECK(!load(save(s)));
}

// An eighth, a sixth and a quarter of the maximum HP; nothing off the ground or with Magic Guard.
void pricksNewcomers() {
	const Data d = plain();
	const auto lost = [&](std::uint8_t layers, Type type, Ability ability) {
		BattleState s = two(kSplash);
		s.spikes[0] = layers;
		Battler in = s.battlers[0];
		in.types = {raw(type), raw(type)};
		in.ability = raw(ability);
		PT_CHECK(go(s, d, in).has_value() && s.spikes[0] == layers && s.arrivals[0].pricked == kFull - s.battlers[0].hp);
		return kFull - s.battlers[0].hp;
	};
	PT_CHECK(lost(1, Type::Normal, Ability{}) == 30 && lost(2, Type::Normal, Ability{}) == 40 && lost(3, Type::Normal, Ability{}) == 60);
	PT_CHECK(lost(3, Type::Flying, Ability{}) == 0 && lost(3, Type::Normal, Ability::Levitate) == 0);
	PT_CHECK(lost(3, Type::Normal, Ability::MagicGuard) == 0);
}

// The holder is of the type of the move that hit it, but for one it is of already and Struggle.
void changesColour() {
	Data d = plain();
	d.moves[kStruggle] = d.moves[kHit];
	const auto types = [&](std::uint16_t move, Type type, std::array<std::uint8_t, 2> own) {
		Data of = d;
		of.moves[move].type = raw(type);
		of.moves[move].accuracy = 100;
		BattleState s = two(move);
		s.battlers[1].ability = raw(Ability::ColorChange);
		s.battlers[1].types = own;
		PT_CHECK(go(s, of).has_value() && s.battlers[1].hp < kFull);
		return s.battlers[1].types;
	};
	const std::array normal{raw(Type::Normal), raw(Type::Normal)}, water{raw(Type::Water), raw(Type::Water)};
	const std::array both{raw(Type::Normal), raw(Type::Water)};
	PT_CHECK(types(kHit, Type::Water, normal) == water);
	PT_CHECK(types(kHit, Type::Water, both) == both);
	PT_CHECK(types(kStruggle, Type::Water, normal) == normal);
}

// Every move of a holder's is Normal, Hidden Power too.
void normalizes() {
	Battler holder = two(kHit).battlers[0];
	holder.ability = raw(Ability::Normalize);
	holder.ivs = 0x3FFFFFFF;
	for (const Effect e : {Effect::PlainDamage, Effect::HiddenPower}) {
		PT_CHECK(hidden(mv(e, 0, 1, raw(Type::Water), 100), holder).type == raw(Type::Normal));
	}
	holder.ability = 0;
	PT_CHECK(hidden(mv(Effect::PlainDamage, 0, 1, raw(Type::Water), 100), holder).type == raw(Type::Water));
}

// Twice the damage where the chart makes the hit weak, and no more elsewhere.
void seesThroughTint() {
	const Data d = plain();
	const auto dealt = [&](Ability ability, Type foe) {
		BattleState s = two(kHit);
		s.battlers[0].ability = raw(ability);
		s.battlers[1].types = {raw(foe), raw(foe)};
		PT_CHECK(go(s, d).has_value());
		return kFull - s.battlers[1].hp;
	};
	PT_CHECK(dealt(Ability::TintedLens, Type::Rock) == 2 * dealt(Ability{}, Type::Rock) && dealt(Ability{}, Type::Rock) > 0);
	PT_CHECK(dealt(Ability::TintedLens, Type::Normal) == dealt(Ability{}, Type::Normal));
}

}  // namespace

void islandRules() {
	laysThree();
	pricksNewcomers();
	changesColour();
	normalizes();
	seesThroughTint();
}
