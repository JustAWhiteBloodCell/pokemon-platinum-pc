// Move effects: the abilities that act as a hit touches their holder (battle.md, Abilities): Static, Poison Point,
// Flame Body, Cute Charm, Effect Spore and Rough Skin.

#include "sim/battle/effects_internal.h"

#include <algorithm>
#include <array>
#include <format>
#include <span>
#include <utility>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

}  // namespace

namespace {

// Static's touch: the toucher is paralysed, unless Limber, or Leaf Guard in sun, keeps it free (the draw is
// made all the same).
Result<void> paralysingTouch(Context &c, std::uint8_t target) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	if (self.status != 0) {
		return {};
	}
	if (self.ability == raw(Ability::Synchronize)) {
		return fail("battle: Static on a battler with Synchronize is not measured");
	}
	if (s.rng.next() % kTouchRoll >= kTouchOdds) {
		return {};
	}
	const bool sunGuard = self.ability == raw(Ability::LeafGuard) && weatherAt(s) == Weather::Sun;
	if (self.ability != raw(Ability::Limber) && !sunGuard) {
		// the game draws fewer after (static-faint1): what it leaves out is not measured
		if (s.battlers[target].hp == 0) {
			return fail("battle: Static's paralysis as its holder faints is not measured");
		}
		self.status |= kParalysed;
	}
	return {};
}

// Flame Body's touch: the toucher is burned, unless Water Veil, Leaf Guard in sun, a Fire type or Safeguard
// on its side keeps it free (the draw is made all the same).
Result<void> burningTouch(Context &c, std::uint8_t target) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	if (self.status != 0) {
		return {};
	}
	if (self.ability == raw(Ability::Synchronize)) {
		return fail("battle: Flame Body on a battler with Synchronize is not measured");
	}
	if (s.rng.next() % kTouchRoll >= kTouchOdds) {
		return {};
	}
	const bool sunGuard = self.ability == raw(Ability::LeafGuard) && weatherAt(s) == Weather::Sun;
	const bool fiery = std::ranges::contains(self.types, raw(Type::Fire));
	if (self.ability != raw(Ability::WaterVeil) && !sunGuard && !fiery && !guarded(s, c.who)) {
		if (s.battlers[target].hp == 0) {
			return fail("battle: Flame Body's burn as its holder faints is not measured");
		}
		self.status |= kBurned;
	}
	return {};
}

// Poison Point's touch: the toucher is poisoned, unless Immunity, Leaf Guard in sun, a Poison or Steel type or
// Safeguard on its side keeps it free (the draw is made all the same).
Result<void> poisoningTouch(Context &c, std::uint8_t target) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	if (self.status != 0) {
		return {};
	}
	if (self.ability == raw(Ability::Synchronize)) {
		return fail("battle: Poison Point on a battler with Synchronize is not measured");
	}
	if (s.rng.next() % kTouchRoll >= kTouchOdds) {
		return {};
	}
	const bool sunGuard = self.ability == raw(Ability::LeafGuard) && weatherAt(s) == Weather::Sun;
	const bool immune =
		std::ranges::contains(self.types, raw(Type::Poison)) || std::ranges::contains(self.types, raw(Type::Steel));
	if (self.ability != raw(Ability::Immunity) && !sunGuard && !immune && !guarded(s, c.who)) {
		if (s.battlers[target].hp == 0) {
			return fail("battle: Poison Point's poison as its holder faints is not measured");
		}
		self.status |= kPoisoned;
	}
	return {};
}

// Cute Charm's touch: one draw; the toucher of the other gender is then infatuated with the holder
// (battle.md, Infatuation). No draw at a toucher already infatuated.
Result<void> infatuatingTouch(Context &c, std::uint8_t target) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	const Battler &holder = s.battlers[target];
	if ((self.condition & kInfatuation) != 0) {
		return {};
	}
	// `likely` (the explainer): no draw as the holder faints; a wild battle ends there, so not measured
	if (holder.hp == 0) {
		return fail("battle: Cute Charm as its holder faints is not measured");
	}
	if (self.ability == raw(Ability::Oblivious)) {
		return fail("battle: Cute Charm on a battler with Oblivious is not measured");
	}
	if (s.rng.next() % kTouchRoll < kTouchOdds && attracted(self, holder, c.data)) {
		self.condition |= kInfatuatedBy << target;
	}
	return {};
}

// Effect Spore's touch: a second draw % 3 picks poison, paralysis or sleep; the toucher's ability or types
// then keep it free with no message, and only a sleep that lands draws its length. Safeguard does not keep it.
struct Spore {
	std::uint32_t status;
	std::array<Ability, 2> keeps;  // the abilities that keep it
	bool poison;                   // Poison and Steel types are kept free
};
constexpr std::array kSpores{Spore{kPoisoned, {Ability::Immunity, Ability::Immunity}, true},
                             Spore{kParalysed, {Ability::Limber, Ability::Limber}, false},
                             Spore{0, {Ability::Insomnia, Ability::VitalSpirit}, false}};

Result<void> sporingTouch(Context &c, std::uint8_t target) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	if (self.status != 0) {
		return {};
	}
	if (self.ability == raw(Ability::Synchronize)) {
		return fail("battle: Effect Spore on a battler with Synchronize is not measured");
	}
	if (s.battlers[target].hp == 0) {
		return fail("battle: Effect Spore as its holder faints is not measured");
	}
	if (s.rng.next() % kTouchRoll >= kTouchOdds) {
		return {};
	}
	const Spore &spore = kSpores[s.rng.next() % kSpores.size()];
	const bool sunGuard = self.ability == raw(Ability::LeafGuard) && weatherAt(s) == Weather::Sun;
	const bool kept = sunGuard || std::ranges::contains(spore.keeps, static_cast<Ability>(self.ability)) ||
	                  (spore.poison && std::ranges::any_of(self.types, [](std::uint8_t t) {
		                   return t == raw(Type::Poison) || t == raw(Type::Steel);
	                   }));
	if (kept) {
		return {};
	}
	const auto loud = [&](const Battler &b) { return (b.condition & kUproarTurns) != 0; };
	if (spore.status == 0 && std::ranges::any_of(std::span(s.battlers).first(s.count), loud)) {
		return fail("battle: Effect Spore's sleep in an uproar is not measured");
	}
	self.status |= spore.status != 0 ? spore.status : s.rng.next() % kLengthSpan + kSleepShortest;
	return {};
}

// Rough Skin's touch: the toucher loses an eighth of its maximum HP, at least 1, with no draw; Magic Guard
// keeps it whole (battle.md, Abilities).
constexpr std::uint16_t kRoughShare = 8;
Result<void> roughTouch(Context &c, std::uint8_t) {
	Battler &self = c.state.battlers[c.who];
	if (self.ability == raw(Ability::MagicGuard)) {
		return {};
	}
	const auto loss = static_cast<std::uint16_t>(std::max(self.maxHp / kRoughShare, 1));
	if (loss >= self.hp) {
		return fail("battle: a toucher fainting from Rough Skin is not measured");
	}
	self.hp = static_cast<std::uint16_t>(self.hp - loss);
	return {};
}

struct Touch {
	Ability ability;
	Result<void> (*touch)(Context &, std::uint8_t);
};
constexpr std::array<Touch, 6> kTouches{{{Ability::Static, paralysingTouch},
                                         {Ability::PoisonPoint, poisoningTouch},
                                         {Ability::FlameBody, burningTouch},
                                         {Ability::CuteCharm, infatuatingTouch},
                                         {Ability::EffectSpore, sporingTouch},
                                         {Ability::RoughSkin, roughTouch}}};

const Touch *touchOf(const Battler &holder) {
	const auto at =
		std::ranges::find_if(kTouches, [&](const Touch &t) { return holder.ability == raw(t.ability); });
	return at == kTouches.end() ? nullptr : &*at;
}

}  // namespace

// After a hit that touched its target: the holder's ability by kTouches, one draw % kTouchRoll below
// kTouchOdds, or Rough Skin's loss with none (battle.md, Abilities). Only a toucher still standing after a
// hit that dealt damage.
Result<void> touched(Context &c, std::uint8_t target, const Action &a) {
	const Touch *t = touchOf(c.state.battlers[target]);
	const bool landed = (c.move.flags & kContact) != 0 && a.hit && a.damage > 0;
	if (t == nullptr || !landed || c.state.battlers[c.who].hp == 0) {
		return {};
	}
	if (c.state.count == kDoubleCount && !abilityActsInDoubles(c.state.battlers[target].ability)) {
		return fail("battle: a touch ability in a double battle is not measured");
	}
	return t->touch(c, target);
}

// A touch of a holder in kTouches on a path whose order is not measured: a strike of a multi-hit move, fixed
// damage, Bide, Beat Up or U-turn (battle.md, Abilities).
Result<void> touchUnmeasured(const Context &c, std::uint8_t target) {
	if (touchOf(c.state.battlers[target]) != nullptr && (c.move.flags & kContact) != 0) {
		return fail("battle: a touch ability after this kind of hit is not measured");
	}
	return {};
}

}  // namespace pt::sim::battle
