// Move effects: the abilities that act as a hit touches their holder (battle.md, Abilities): Static, Poison Point,
// Flame Body, Cute Charm, Effect Spore, Rough Skin and Aftermath.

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
Result<void> paralysingTouch(Context &c, std::uint8_t) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	if (self.status != 0) {
		return {};
	}
	if (s.rng.next() % kTouchRoll >= kTouchOdds) {
		return {};
	}
	const bool sunGuard = self.ability == raw(Ability::LeafGuard) && weatherAt(s) == Weather::Sun;
	if (self.ability != raw(Ability::Limber) && !sunGuard) {
		self.status |= kParalysed;
	}
	return {};
}

// Flame Body's touch: the toucher is burned, unless Water Veil, Leaf Guard in sun, a Fire type or Safeguard
// on its side keeps it free (the draw is made all the same).
Result<void> burningTouch(Context &c, std::uint8_t) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	if (self.status != 0) {
		return {};
	}
	if (s.rng.next() % kTouchRoll >= kTouchOdds) {
		return {};
	}
	const bool sunGuard = self.ability == raw(Ability::LeafGuard) && weatherAt(s) == Weather::Sun;
	const bool fiery = std::ranges::contains(self.types, raw(Type::Fire));
	if (self.ability != raw(Ability::WaterVeil) && !sunGuard && !fiery && !guarded(s, c.who)) {
		self.status |= kBurned;
	}
	return {};
}

// Poison Point's touch: the toucher is poisoned, unless Immunity, Leaf Guard in sun, a Poison or Steel type or
// Safeguard on its side keeps it free (the draw is made all the same).
Result<void> poisoningTouch(Context &c, std::uint8_t) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	if (self.status != 0) {
		return {};
	}
	if (s.rng.next() % kTouchRoll >= kTouchOdds) {
		return {};
	}
	const bool sunGuard = self.ability == raw(Ability::LeafGuard) && weatherAt(s) == Weather::Sun;
	const bool immune =
		std::ranges::contains(self.types, raw(Type::Poison)) || std::ranges::contains(self.types, raw(Type::Steel));
	if (self.ability != raw(Ability::Immunity) && !sunGuard && !immune && !guarded(s, c.who)) {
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
	if (holder.hp == 0) {  // no draw as the holder faints (battle.md, Abilities: Cute Charm)
		return {};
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
	if (spore.status == 0 && keptAwake(s, self)) {
		return {};  // battle-moves-3.md, Uproar
	}
	self.status |= spore.status != 0 ? spore.status : s.rng.next() % kLengthSpan + kSleepShortest;
	return {};
}

// The mover loses `loss` HP to the ability of `holder`, which it touched.
void loseTo(Context &c, std::uint8_t holder, std::uint16_t loss) {
	Battler &self = c.state.battlers[c.who];
	self.hp = static_cast<std::uint16_t>(self.hp - loss);
	c.turn.touchLosses.push_back({.action = c.turn.actions.size(), .battler = c.who, .by = holder,
	                              .ability = c.state.battlers[holder].ability, .hp = self.hp});
}

// Rough Skin's touch: the toucher loses an eighth of its maximum HP, at least 1, with no draw; Magic Guard
// keeps it whole (battle.md, Abilities).
constexpr std::uint16_t kRoughShare = 8;
Result<void> roughTouch(Context &c, std::uint8_t target) {
	const Battler &self = c.state.battlers[c.who];
	if (self.ability == raw(Ability::MagicGuard)) {
		return {};
	}
	const auto loss = static_cast<std::uint16_t>(std::max(self.maxHp / kRoughShare, 1));
	loseTo(c, target, std::min(loss, self.hp));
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

// What Synchronize passes back, and the types and the ability that keep it off (battle.md, Synchronize after a touch).
struct Returned {
	std::uint32_t status;
	std::array<Type, 2> types;
	Ability keeps;
};
constexpr std::array kReturned{Returned{kPoisoned, {Type::Poison, Type::Steel}, Ability::Immunity},
                               Returned{kBurned, {Type::Fire, Type::Fire}, Ability::WaterVeil},
                               Returned{kParalysed, {}, Ability::Limber}};

// Synchronize on the toucher: the holder takes the status its touch gave, with no draw, unless it has one or cannot take
// it. Sleep does not come back.
void passedBack(BattleState &s, std::uint8_t toucher, std::uint8_t target) {
	Battler &holder = s.battlers[target];
	const auto *back = std::ranges::find(kReturned, s.battlers[toucher].status, &Returned::status);
	if (back == kReturned.end() || holder.hp == 0 || holder.status != 0) {
		return;
	}
	const bool typed = back->status != kParalysed && std::ranges::any_of(holder.types, [&](std::uint8_t t) {
		return std::ranges::contains(back->types, static_cast<Type>(t));
	});
	const bool sunGuard = holder.ability == raw(Ability::LeafGuard) && weatherAt(s) == Weather::Sun;
	if (typed || sunGuard || holder.ability == raw(back->keeps) || guarded(s, target)) {
		return;
	}
	holder.status |= back->status;
	showAbility(s, toucher);
}

// Color Change (battle.md, Color Change): a holder still standing after a hit that dealt damage is of the move's type, both
// its types, unless it was of it already. No draw; Struggle and a move with no power in its record leave it.
void recoloured(Context &c, std::uint8_t target, const Action &a) {
	Battler &holder = c.state.battlers[target];
	const std::uint8_t type = hidden(c.move, c.state.battlers[c.who]).type;
	if (holder.ability != raw(Ability::ColorChange) || holder.hp == 0 || !a.hit || a.damage == 0 || c.data.moves[c.id].power == 0 ||
	    c.id == raw(MoveId::Struggle) || std::ranges::contains(holder.types, type)) {
		return;
	}
	holder.types = {type, type};
	showAbility(c.state, target);
}

}  // namespace

// After a hit that touched its target: the holder's ability by kTouches, one draw % kTouchRoll below
// kTouchOdds, or Rough Skin's loss with none (battle.md, Abilities). Only a toucher still standing after a
// hit that dealt damage. Color Change acts here too, for a hit that did not touch.
Result<void> touched(Context &c, std::uint8_t target, const Action &a) {
	recoloured(c, target, a);
	const Touch *t = touchOf(c.state.battlers[target]);
	const bool landed = (c.move.flags & kContact) != 0 && a.hit && a.damage > 0;
	if (t == nullptr || !landed || c.state.battlers[c.who].hp == 0) {
		return {};
	}
	const Battler before = c.state.battlers[c.who];
	const Result<void> done = t->touch(c, target);
	if (done && c.state.battlers[c.who] != before) {
		showAbility(c.state, target);
		if (before.status == 0 && before.ability == raw(Ability::Synchronize)) {
			passedBack(c.state, c.who, target);
		}
	}
	return done;
}

// A hit of a move with its own amount, once its damage is dealt: the touch, then the faints, the target's before the
// mover's (battle.md, The touch at moves with their own damage).
Result<void> answered(Context &c, std::uint8_t target, const Action &a) {
	const Battler &self = c.state.battlers[c.who];
	const bool stood = self.hp > 0;
	if (auto r = touched(c, target, a); !r) {
		return r;
	}
	const bool felled = stood && self.hp == 0;
	if (auto r = fainted(c, target); !r) {
		return r;
	}
	return felled ? knockedOut(c.state, c.who, c.data, c.turn) : Result<void>{};
}

// A touch of a holder in kTouches on a path whose order is not measured: Beat Up or a one-hit knock-out (battle.md,
// Abilities).
Result<void> touchUnmeasured(const Context &c, std::uint8_t target) {
	if (touchOf(c.state.battlers[target]) != nullptr && (c.move.flags & kContact) != 0) {
		return fail("battle: a touch ability after this kind of hit is not measured");
	}
	return {};
}

// Whether `target` is down with Aftermath from a move of `c.who`'s that touches.
static bool bursts(const Context &c, std::uint8_t target) {
	const Battler &holder = c.state.battlers[target];
	return holder.hp == 0 && holder.ability == raw(Ability::Aftermath) && target != c.who && (c.move.flags & kContact) != 0;
}

// Aftermath as its holder falls (battle.md, Aftermath): the mover loses a quarter of its maximum HP, at least 1, with
// no draw, and may fall after the holder; none with Magic Guard, or beside a standing battler with Damp.
void burst(Context &c, std::uint8_t target) {
	constexpr std::uint16_t kBurstLossShare = 4;
	BattleState &s = c.state;
	const Battler &self = s.battlers[c.who];
	if (!bursts(c, target) || self.hp == 0 || self.ability == raw(Ability::MagicGuard)) {
		return;
	}
	for (std::uint8_t b = 0; b < s.count; ++b) {
		if (standing(s, b) && s.battlers[b].ability == raw(Ability::Damp)) {
			return;
		}
	}
	loseTo(c, target, static_cast<std::uint16_t>(std::clamp<int>(self.maxHp / kBurstLossShare, 1, self.hp)));
}

}  // namespace pt::sim::battle
