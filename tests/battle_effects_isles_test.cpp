// What the islands past the League meet (docs/re/battle-moves-4.md, Spikes to Psycho Shift; battle.md, Abilities): Spikes, Healing Wish,
// Gastro Acid, Snatch, Grudge, Psycho Shift, Color Change and Tinted Lens.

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
constexpr std::uint16_t kTold = 200, kCharm = 201;  // what each test gives a move of its own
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

// A copy of `b` behind the battler of `side`.
void behind(BattleState &s, int side, Battler b) {
	(side == 1 ? s.reserve : s.playerBench)[0] = b;
	(side == 1 ? s.reserveMember : s.playerBenchMember)[0] = 1;
	(side == 1 ? s.reserves : s.playerReserves) = 1;
	(side == 1 ? s.enemyParty : s.playerParty) = 2;
}

// The user falls and is out of the party, its member comes in whole with no status; with nobody behind it the move fails.
void wishesHealing() {
	Data d = plain();
	d.moves[kTold] = mv(Effect::HealingWish, 2, 0, raw(Type::Psychic), 0);
	d.moves[kTold].target = raw(Target::User);
	for (const int side : {0, 1}) {
		BattleState s = two(kSplash);
		s.battlers[static_cast<std::size_t>(side)].moves[0] = kTold;
		BattleState alone = s;
		Battler next = s.battlers[0];
		next.species = 16;
		next.hp = 3;
		next.status = kBurned;
		behind(s, side, next);
		int falls = 0;
		const auto t = step(s, {.player = {Choice{.slot = 0, .passTo = 1}}, .enemySlot = 0, .foeFell = [&](BattleState &now, Turn &) -> Result<void> {
			PT_CHECK(now.battlers[1].hp == 0);
			++falls;
			return {};
		}}, d);
		const Battler &in = s.battlers[static_cast<std::size_t>(side)];
		PT_CHECK(t && in.species == 16 && in.hp == kFull && in.status == 0 && !s.over && falls == side);
		PT_CHECK(t && t->gaveItself[static_cast<std::size_t>(side)] && t->gaveItself[static_cast<std::size_t>(side)]->hp == 0);
		PT_CHECK((side == 1 ? s.reserves : s.playerReserves) == 0 && (side == 1 ? t->forcedIn : t->playerForcedIn) == 1);
		PT_CHECK(go(alone, d).has_value() && alone.battlers[static_cast<std::size_t>(side)].hp == kFull);
	}
}

// Thick Fat halves a Fire move no more once Gastro Acid landed; a second use fails, as one at Multitype does.
void putsOutAbilities() {
	Data d = plain();
	d.moves[kTold] = mv(Effect::GastroAcid, 2, 0, raw(Type::Poison), 100);
	BattleState s = two(kTold);
	s.battlers[1].ability = raw(Ability::ThickFat);
	BattleState other = s;
	PT_CHECK(go(s, d).has_value() && s.battlers[1].ability == 0 && (s.battlers[1].moveEffects & kAbilityOut) != 0);
	PT_CHECK(s.ownAbility[1] == raw(Ability::ThickFat) && load(save(s)) == s);
	const auto again = go(s, d);
	PT_CHECK(again && !again->actions.front().hit);
	other.battlers[1].ability = raw(Ability::Multitype);
	PT_CHECK(go(other, d).has_value() && other.battlers[1].ability == raw(Ability::Multitype) && (other.battlers[1].moveEffects & kAbilityOut) == 0);
}

// Snatch takes the other's raise and no second one; a move aimed at the foe is left.
void snatches() {
	Data d = plain();
	d.moves[kTold] = mv(Effect::Snatch, 2, 0, raw(Type::Dark), 0, 4);
	d.moves[kTold].target = raw(Target::Varies);
	d.moves[kCharm] = mv(Effect::SharplyRaiseAttack, 2, 0, raw(Type::Normal), 0);
	d.moves[kCharm].target = raw(Target::User);
	d.moves[kCharm].flags = kSnatchable;
	BattleState s = two(kTold);
	s.battlers[1].moves[0] = kCharm;
	const auto t = go(s, d);
	PT_CHECK(t && s.battlers[0].stages[Attack] == kNeutralStage + 2 && s.battlers[1].stages[Attack] == kNeutralStage);
	PT_CHECK(t && t->actions.back().snatchedFrom == 1 && t->actions.back().battler == 0 && !t->snatching[0]);
	BattleState plainly = two(kTold);
	PT_CHECK(go(plainly, d).has_value() && plainly.battlers[0].stages[Attack] == kNeutralStage);
	BattleState late = two(kTold);
	late.battlers[1].moves[0] = kTold;
	const auto both = go(late, d);
	PT_CHECK(both && both->actions.size() == 2 && both->actions[0].hit && !both->actions[1].hit);

	// In a double battle: from the user's partner too, and the second that waits takes it from the first that took it.
	const auto four = [&](std::array<std::uint16_t, 4> moves) {
		BattleState all = two(kSplash);
		all.count = 4;
		all.battlers[2] = all.battlers[0];
		all.battlers[3] = all.battlers[1];
		for (std::size_t b = 0; b < 4; ++b) {
			all.battlers[b].moves[0] = moves[b];
			all.battlers[b].speed = static_cast<std::uint16_t>(100 - 10 * b);
		}
		const auto played = step(all, {.player = {Choice{0, 0}, Choice{0, 2}}}, d);
		PT_CHECK(played.has_value());
		std::array<int, 4> raised{};
		for (std::size_t b = 0; b < 4; ++b) {
			raised[b] = all.battlers[b].stages[Attack] - kNeutralStage;
		}
		return raised;
	};
	PT_CHECK((four({kTold, kSplash, kCharm, kSplash}) == std::array{2, 0, 0, 0}));
	PT_CHECK((four({kTold, kSplash, kSplash, kCharm}) == std::array{2, 0, 0, 0}));
	PT_CHECK((four({kTold, kTold, kSplash, kCharm}) == std::array{0, 2, 0, 0}));
	PT_CHECK((four({kTold, kSplash, kCharm, kCharm}) == std::array{2, 0, 0, 2}));
}

// The move that fells a battler with a grudge has no PP left; Struggle has none to lose, and the grudge ends as its holder acts.
void bearsGrudges() {
	Data d = plain();
	d.moves[kStruggle] = d.moves[kHit];
	d.moves[kTold] = mv(Effect::Grudge, 2, 0, raw(Type::Ghost), 0);
	d.moves[kTold].target = raw(Target::User);
	BattleState s = two(kTold);
	PT_CHECK(go(s, d).has_value() && (s.battlers[0].moveEffects & kGrudging) != 0);
	s.battlers[0].moves[0] = kSplash;
	BattleState felled = s;
	PT_CHECK(go(s, d).has_value() && (s.battlers[0].moveEffects & kGrudging) == 0);
	felled.battlers[0].hp = 1;
	felled.battlers[0].speed = 1;
	felled.battlers[1].moves[0] = kHit;
	const auto t = go(felled, d);
	PT_CHECK(t && felled.battlers[0].hp == 0 && felled.battlers[1].pp[0] == 0 && t->actions.back().emptied == kHit);
}

// The status goes over, and Synchronize sends it back; a Fire type does not take a burn, which the user keeps; with none it fails.
void shiftsStatus() {
	Data d = plain();
	d.moves[kTold] = mv(Effect::PsychoShift, 2, 0, raw(Type::Psychic), 100);
	const auto after = [&](std::uint32_t own, Type foe, bool goes, std::uint8_t ability = 0) {
		BattleState s = two(kTold);
		s.battlers[0].status = own;
		s.battlers[1].types = {raw(foe), raw(foe)};
		s.battlers[1].ability = ability;
		const auto t = go(s, d);
		PT_CHECK(t && t->actions.front().hit == goes);
		return std::array{s.battlers[0].status, s.battlers[1].status};
	};
	PT_CHECK((after(kParalysed, Type::Normal, true) == std::array{std::uint32_t{0}, kParalysed}));
	PT_CHECK((after(kBurned, Type::Fire, false) == std::array{kBurned, std::uint32_t{0}}));
	PT_CHECK((after(kParalysed, Type::Normal, true, raw(Ability::Synchronize)) == std::array{kParalysed, kParalysed}));
	PT_CHECK((after(0, Type::Normal, false) == std::array{std::uint32_t{0}, std::uint32_t{0}}));
}

}  // namespace

void islandRules() {
	wishesHealing();
	putsOutAbilities();
	snatches();
	bearsGrudges();
	shiftsStatus();
	laysThree();
	pricksNewcomers();
	changesColour();
	normalizes();
	seesThroughTint();
	guardRules();  // the places past the League
}
