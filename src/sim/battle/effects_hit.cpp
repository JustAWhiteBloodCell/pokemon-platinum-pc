// Move effects: a hit: aiming, accuracy, critical hits, a faint, experience, drain and recoil, chances
// after a hit, and one target of a damaging move (battle.md, A move's draws).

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

// The HP a hit of `amount` takes from `target`: at most what it has, and one short of that after Endure took this turn
// or from False Swipe (battle-moves.md, Endure; False Swipe).
std::uint16_t taken(const Context &c, std::uint8_t target, std::uint32_t amount) {
	const std::uint16_t hp = c.state.battlers[target].hp;
	if (amount < hp) {
		return static_cast<std::uint16_t>(amount);
	}
	const bool spared = c.turn.endured[target] || c.move.effect == Effect::FalseSwipe;
	return spared && hp > 0 ? static_cast<std::uint16_t>(hp - 1) : hp;
}

// The foes of `b` in battler order.
std::array<std::uint8_t, 2> foesOf(std::uint8_t b) {
	return b % 2 == 0 ? std::array<std::uint8_t, 2>{1, 3} : std::array<std::uint8_t, 2>{0, 2};
}

// The chosen foe, or when it is down a retarget: the draw's low bit picks a foe, the other when that one is down
// (battle-doubles.md, Double battles).
std::uint8_t aimAt(BattleState &s, std::uint8_t who, std::uint8_t chosen) {
	// Follow Me on the other side draws the move to its user while it stands (battle-moves.md, Follow Me).
	const std::uint8_t follow = s.followed[(who + 1u) % kSides];
	if (follow != kNoBattler && standing(s, follow)) {
		return follow;
	}
	if (standing(s, chosen)) {
		return chosen;
	}
	const auto foes = foesOf(who);
	const std::uint8_t target = foes[s.rng.next() & 1];
	return standing(s, target) ? target : (foes[0] == target ? foes[1] : foes[0]);
}

// The accuracy hook: the draw at `target`; under `who`'s Lock-On a miss still hits (battle-moves.md,
// Lock-On).
// Whether the target's protection stops the move: it protected itself this turn and the move respects it (battle.md,
// Protect and Detect).
bool shielded(const Context &c, std::uint8_t target, const Move &m) {
	return target != c.who && c.turn.shielded[target] && (m.flags & kProtectable) != 0;
}

// Whether Soundproof on `target` blocks the move: a sound move, an attacker without Mold Breaker (battle.md,
// Abilities).
bool soundproofed(const Context &c, std::uint8_t target) {
	const Battler &at = c.state.battlers[target];
	const bool breaks = c.state.battlers[c.who].ability == raw(Ability::MoldBreaker);
	return at.ability == raw(Ability::Soundproof) && !breaks &&
	       std::ranges::contains(kSoundMoves, static_cast<MoveId>(c.id));
}

// Whether No Guard on either battler makes the move hit, the accuracy draw made and not read (battle.md, Abilities).
bool unguarded(const Context &c, std::uint8_t target) {
	return c.state.battlers[c.who].ability == raw(Ability::NoGuard) ||
	       c.state.battlers[target].ability == raw(Ability::NoGuard);
}

// The accuracy draw; a protection, then Soundproof, makes the move miss after it.
Result<bool> aimHits(Context &c, std::uint8_t target, const Move &m) {
	BattleState &s = c.state;
	const std::uint8_t who = c.who;
	const auto draw = static_cast<std::uint16_t>(s.rng.next());
	Result<bool> hit = true;
	if (!unguarded(c, target)) {
		hit = hits(s.battlers[who], s.battlers[target], m, draw, s.gravity != 0, veiled(s, who, target));
	}
	if (hit && s.locked[target] != 0 && s.lockedBy[target] == who) {
		hit = true;
	}
	if (hit && shielded(c, target, m)) {
		return false;
	}
	if (soundproofed(c, target)) {
		if (c.state.count == kDoubleCount) {
			return fail("battle: Soundproof in a double battle is not measured");
		}
		return false;  // a miss already made blocks too: one outcome
	}
	return hit;
}

// The damage hook's critical hit: the draw at the stage of Focus Energy and the move, which Lucky Chant on
// the target's side ignores (battle.md, Critical hits; battle-moves.md, Focus Energy; Slash; Lucky Chant). A
// move of effect 43 adds its stage again at each target after the first (`reached`). Super Luck, Sniper,
// Battle Armor and Shell Armor are refused.
Result<bool> criticalHit(BattleState &s, std::uint8_t who, std::uint8_t target, const Move &move,
                         std::uint8_t reached) {
	const auto by = static_cast<Ability>(s.battlers[who].ability), at = static_cast<Ability>(s.battlers[target].ability);
	if (by == Ability::SuperLuck || by == Ability::Sniper || at == Ability::BattleArmor || at == Ability::ShellArmor) {
		return fail("battle: a critical hit with Super Luck or Sniper, or at Battle Armor or Shell Armor, is not measured");
	}
	const bool focused = (s.battlers[who].condition & kFocused) != 0;
	const std::size_t stage = (focused ? kFocusedCriticalStages : 0u) +
	                          (move.effect == Effect::HighCritical ? kHighCriticalStages * (reached + 1u) : 0u) +
	                          (move.effect == Effect::CrossPoison ? kHighCriticalStages : 0u);
	const std::uint32_t odds = kCriticalOdds[std::min(stage, kCriticalOdds.size() - 1)];
	return s.rng.next() % odds == 0 && s.chant[target % 2] == 0;
}

std::uint8_t randomFactor(BattleState &s) {
	return static_cast<std::uint8_t>(kRandomTop - s.rng.next() % kRandomSpan);
}

// A foe's experience, shared between the player's standing battlers (battle-doubles.md, Double battles:
// experience).


Result<void> knockedOut(BattleState &s, std::uint8_t target, const Data &data, Turn &turn) {
	Battler &foe = s.battlers[target];
	if (foe.hp != 0) {
		return {};
	}
	if (foe.ability == raw(Ability::Aftermath)) {
		return fail("battle: a faint with Aftermath is not played");  // battle.md, Abilities
	}
	foe.stages.fill(kNeutralStage);
	foe.condition = 0;
	foe.moveEffects = 0;
	foe.counters = 0;
	let(s, target);
	s.trapper[target] = kNoBattler;
	// A single battle's experience is given as the battle ends.
	return target % 2 == 1 && s.count == 4 ? giveExperience(s, foe, data, turn) : Result<void>{};
}


Result<void> giveExperience(BattleState &s, const Battler &foe, const Data &data, Turn &turn) {
	// In a multi battle battler 2 is the partner's, which gains nothing (battle-doubles.md, Multi battles).
	const bool partnerGains = !s.multi && standing(s, 2);
	const auto share = static_cast<std::uint8_t>(standing(s, 0) + (partnerGains ? 1 : 0));
	for (std::uint8_t b : {std::uint8_t{0}, std::uint8_t{2}}) {
		Battler &winner = s.battlers[b];
		if (!standing(s, b) || (b == 2 && !partnerGains)) {
			continue;
		}
		auto gained = gain(winner, foe, Kind::Trainer, data, winner.trainerId != s.playerId, share);
		if (!gained) {
			return std::unexpected(gained.error());
		}
		turn.gains.push_back({.battler = b, .gain = std::move(*gained)});
	}
	return {};
}

// Damage dealt to `target`, with the hooks after it: Bide's store (battle-moves.md, Bide) and the hit Counter
// and Mirror Coat answer (battle-moves.md, Counter and Mirror Coat).
void strike(Context &c, std::uint8_t target, std::uint16_t dealt) {
	BattleState &s = c.state;
	Battler &foe = s.battlers[target];
	foe.hp = static_cast<std::uint16_t>(foe.hp - dealt);
	if (dealt != 0 && c.move.kind != raw(MoveKind::Status)) {
		c.turn.struck[target][c.move.kind] = {.damage = dealt, .from = c.who};
		s.hitBy[target] = c.id;
	}
	if ((foe.condition & kBideTurns) != 0) {
		s.stored[target] = static_cast<std::uint16_t>(s.stored[target] + dealt);
		s.struckBy[target] = c.who;
	}
	// A raging battler still standing gains an attack stage, with no draw (battle-moves.md, Rage).
	if ((foe.condition & kRaging) != 0 && foe.hp > 0 && foe.stages[Attack] != kMaxStage) {
		++foe.stages[Attack];
	}
}

// A faint in `c.who`'s action; a bonded foe takes the user down with it, the user's own faint after its
// (battle-moves.md, Destiny Bond).
Result<void> fainted(Context &c, std::uint8_t target) {
	Battler &foe = c.state.battlers[target], &self = c.state.battlers[c.who];
	const bool bonded = foe.hp == 0 && (foe.condition & kDestinyBond) != 0 && target % 2 != c.who % 2 && self.hp > 0;
	if (auto r = knockedOut(c.state, target, c.data, c.turn); !r || !bonded) {
		return r;
	}
	c.turn.bonded[c.who] = true;
	self.hp = 0;
	return knockedOut(c.state, c.who, c.data, c.turn);
}

Action actionOf(const Context &c, std::uint8_t target) {
	return Action{.battler = c.who, .slot = c.choice.slot, .target = target, .move = c.id};
}

std::unexpected<Error> untouchable(const Context &c, std::uint8_t target) {
	return fail(std::format("battle: move {} on battler {}, which its type cannot touch, is not measured", c.id,
	                        target));
}

using AfterHit = Result<void> (*)(Context &, std::uint8_t target, Action &);

// Drain: the user gains half the HP the target lost (battle.md, Drain).
// Whether Safeguard covers `target`'s side (battle-moves.md, Safeguard).
bool guarded(const BattleState &s, std::uint8_t target) {
	return s.safeguard[target % kSides] != 0;
}

// The secondary chances Safeguard stops after their draw (battle-moves.md, Safeguard).
constexpr std::array kStatusChances{Effect::ParalysisChance, Effect::ConfusionChance, Effect::PoisonChance,
                                    Effect::BurnChance,      Effect::BurnAndThaw,     Effect::FreezeChance,
                                    Effect::IceFang,         Effect::FireFang,        Effect::ThunderFang,
                                    Effect::PoisonFang,      Effect::CrossPoison};

Result<void> drainAfter(Context &c, std::uint8_t target, Action &a) {
	Battler &self = c.state.battlers[c.who];
	if (a.damage == 0) {
		return {};
	}
	if (c.state.battlers[target].ability == Ability::LiquidOoze) {
		return fail("battle: a drain move on a battler with Liquid Ooze is not measured");
	}
	a.drained = drained(self, a.damage);
	self.hp = static_cast<std::uint16_t>(self.hp + a.drained);
	return {};
}

// Recoil: the user loses a share of the HP the target lost, at least 1, also when the target faints (battle.md,
// Recoil).
Result<void> recoil(Context &c, Action &a, std::uint16_t share) {
	Battler &self = c.state.battlers[c.who];
	if (a.damage == 0) {
		return {};
	}
	a.recoiled = std::max<std::uint16_t>(1, a.damage / share);
	if (self.ability == Ability::RockHead || self.ability == Ability::MagicGuard || self.ability == Ability::Reckless ||
	    a.recoiled >= self.hp) {
		return fail("battle: recoil with Rock Head, Magic Guard or Reckless, or that knocks the user out, is not "
		            "measured");
	}
	self.hp = static_cast<std::uint16_t>(self.hp - a.recoiled);
	return {};
}

Result<void> quarterRecoil(Context &c, std::uint8_t, Action &a) {
	return recoil(c, a, kRecoilShare);
}

Result<void> thirdRecoil(Context &c, std::uint8_t, Action &a) {
	return recoil(c, a, kRecoilThirdShare);
}

// Close Combat: the user's defence, then its special defence, one stage down with no draw, also when the target
// faints; a stage at its floor stays (battle-moves.md, Close Combat).
Result<void> lowerOwnDefences(Context &c, std::uint8_t, Action &) {
	Battler &self = c.state.battlers[c.who];
	if (self.ability == Ability::Simple) {
		return fail("battle: Close Combat with Simple is not measured");
	}
	for (const Stage stage : {Defence, SpDefence}) {
		if (self.stages[stage] > kMinStage) {
			self.stages[stage] -= 1;
		}
	}
	return {};
}

// Rapid Spin: after the hit, the user's bind and Leech Seed end. Its side's Stealth Rock and Toxic Spikes are
// refused: whether it clears them is a `guess` (battle-moves.md, Rapid Spin).
Result<void> spinAfter(Context &c, std::uint8_t, Action &) {
	BattleState &s = c.state;
	const std::size_t side = c.who % kSides;
	if (s.rocks[side] || s.toxicSpikes[side] != 0) {
		return fail("battle: Rapid Spin with hazards on the user's side is not measured");
	}
	Battler &self = s.battlers[c.who];
	self.condition &= ~kTrapTurns;
	s.trapper[c.who] = kNoBattler;
	self.moveEffects &= ~(kSeeded | kSeeder);
	return {};
}

// What a damaging hit does to its user, by the move's effect.
// Wake-Up Slap wakes a target it leaves standing (battle-moves.md, Wake-Up Slap).
Result<void> wakeAfter(Context &c, std::uint8_t target, Action &) {
	Battler &foe = c.state.battlers[target];
	if (foe.hp > 0) {
		foe.status &= ~kSleepTurns;
	}
	return {};
}

const std::array<std::pair<Effect, AfterHit>, 6> kAfterHits{{
	{Effect::RapidSpin, spinAfter},
	{Effect::WakeUpSlap, wakeAfter},
	{Effect::Drain, drainAfter},
	{Effect::Recoil, quarterRecoil},
	{Effect::RecoilThird, thirdRecoil},
	{Effect::LowerOwnDefences, lowerOwnDefences},
}};

Result<void> afterHit(Context &c, std::uint8_t target, Action &a) {
	for (const auto &[e, after] : kAfterHits) {
		if (e == c.move.effect) {
			return after(c, target, a);
		}
	}
	return {};
}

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

struct Touch {
	Ability ability;
	Result<void> (*touch)(Context &, std::uint8_t);
};
constexpr std::array<Touch, 5> kTouches{{{Ability::Static, paralysingTouch},
                                         {Ability::PoisonPoint, poisoningTouch},
                                         {Ability::FlameBody, burningTouch},
                                         {Ability::CuteCharm, infatuatingTouch},
                                         {Ability::EffectSpore, sporingTouch}}};

const Touch *touchOf(const Battler &holder) {
	const auto at =
		std::ranges::find_if(kTouches, [&](const Touch &t) { return holder.ability == raw(t.ability); });
	return at == kTouches.end() ? nullptr : &*at;
}

}  // namespace

// After a hit that touched its target: the holder's ability by kTouches, one draw % kTouchRoll below
// kTouchOdds (battle.md, Abilities). Only a toucher still standing after a hit that dealt damage.
Result<void> touched(Context &c, std::uint8_t target, const Action &a) {
	const Touch *t = touchOf(c.state.battlers[target]);
	const bool landed = (c.move.flags & kContact) != 0 && a.hit && a.damage > 0;
	if (t == nullptr || !landed || c.state.battlers[c.who].hp == 0) {
		return {};
	}
	if (c.state.count == kDoubleCount) {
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

// The chance after a damaging hit, by the move's effect (battle.md: Paralysis, Confusion, Burn and poison, Stat drops
// by chance, Wrap and Bind, Freeze, Flinching), then the after-hit hook of a Fire hit on a frozen target.
Result<void> secondary(Context &c, std::uint8_t target, Action &a) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who], &foe = s.battlers[target];
	const Move &m = c.move;
	const auto e = static_cast<Effect>(m.effect);
	const auto take = [](Result<bool> r, bool &into) -> Result<void> {
		if (!r) {
			return std::unexpected(r.error());
		}
		into = *r;
		return {};
	};
	Result<void> r{};
	if (guarded(s, target) && std::ranges::find(kStatusChances, e) != kStatusChances.end()) {
		// the chance's draw is made; Safeguard stops what it would give (battle-moves.md, Safeguard)
		s.rng.next();
	} else if (e == Effect::ParalysisChance || e == Effect::ThunderFang) {
		r = take(chanceToParalyse(s.rng, self, foe, m), a.paralysedTarget);
	} else if (e == Effect::ConfusionChance) {
		r = take(chanceToConfuse(s.rng, self, foe, m), a.confusedTarget);
	} else if (e == Effect::PoisonChance || e == Effect::BurnChance || e == Effect::BurnAndThaw ||
	           e == Effect::FireFang || e == Effect::PoisonFang || e == Effect::CrossPoison) {
		Lcg peek = s.rng;
		if ((foe.status & kFreezeBit) != 0 && peek.next() % kPercent < m.effectChance) {
			return fail("battle: a burn chance passed on a frozen target is not measured: which comes first, the burn "
			            "or the thaw");
		}
		r = take(chanceToBurnOrPoison(s.rng, self, foe, m), a.statusTarget);
	} else if (lowersByChance(m)) {
		r = take(chanceToLower(s.rng, self, foe, m, s.mist[target % kSides] != 0), a.lowered);
	} else if (e == Effect::Trap || e == Effect::Whirlpool) {
		if ((foe.condition & kTrapTurns) == 0) {
			hold(s.rng, foe);
			if ((foe.condition & kTrapTurns) != 0) {
				s.trapper[target] = c.who;
			}
		}
	} else if ((e == Effect::IceFang || e == Effect::FreezeChance) && s.weather == Weather::Sun) {
		return fail("battle: a freeze chance in sun is not measured");  // battle-moves.md, Sunny Day
	} else if (e == Effect::IceFang || e == Effect::FreezeChance) {
		r = take(chanceToFreeze(s.rng, self, foe, m), a.statusTarget);
	} else if (e == Effect::Chatter && self.species == kChatot && foe.hp > 0) {
		// A foe Chatot's confusion chance, a draw % 100 at most the chance (battle-moves.md, Chatter).
		Move chattered = m;
		chattered.effectChance = kFoeChatterChance + 1;
		r = take(chanceToConfuse(s.rng, self, foe, chattered), a.confusedTarget);
	} else if (e == Effect::Rampage && (self.condition & kRampageTurns) == 0) {
		// Petal Dance's turns, a draw % 2 + 2, set by its first hit (battle-moves.md, Petal Dance).
		self.condition |= (s.rng.next() % kRampageSpread + kRampageLeast) << kRampageShift;
	} else if (e == Effect::Uproar && (self.condition & kUproarTurns) == 0) {
		// The uproar's turns, a draw % 4 + 3, set by its first hit (battle-moves.md, Uproar).
		self.condition |= (s.rng.next() % kUproarSpread + kUproarLeast) << kUproarShift;
	} else if (const RaiseChance *raise = raiseChanceOf(m)) {
		r = take(chanceToRaise(s.rng, self, foe, m, *raise), a.raisedSelf);
	}
	if (!r) {
		return r;
	}
	if (e == Effect::FlinchChance || e == Effect::Stomp || e == Effect::Twister || e == Effect::IceFang ||
	    e == Effect::FireFang || e == Effect::ThunderFang || e == Effect::FakeOut) {
		bool flinched = false;
		if (auto f = take(chanceToFlinch(s.rng, self, foe, m), flinched); !f) {
			return f;
		}
		c.turn.flinched[target] = c.turn.flinched[target] || flinched;
	}
	if (m.type == Type::Fire && a.damage > 0 && foe.hp > 0 && (foe.status & kFreezeBit) != 0) {
		if (self.ability == Ability::Normalize) {
			return fail("battle: a Fire move with Normalize on a frozen target is not measured");
		}
		foe.status &= ~kFreezeBit;  // battle.md, Freeze
	}
	return {};
}

// A move its target takes nothing from: of a type it cannot touch, or a Ground move at a battler with Levitate
// (battle.md, A type it cannot touch).
bool unhurt(const Move &m, const Battler &target, const formats::move::TypeTable &types) {
	return untouched(m, target, types) || (m.type == Type::Ground && target.ability == Ability::Levitate);
}

// The moves that reach a battler in the air, and underground (battle-moves.md, Bounce; Dig).
constexpr std::array kReachAloft{Effect::Gust, Effect::Twister};
constexpr std::array kReachUnderground{Effect::Earthquake, Effect::Magnitude};

// Whether `target` is in the air from Bounce or underground from Dig, out of the move's reach.
bool aloft(const Context &c, std::uint8_t target, const Move &m) {
	const Battler &b = c.state.battlers[target];
	const auto e = static_cast<Effect>(m.effect);
	return (airborne(b, c.data) && !std::ranges::contains(kReachAloft, e)) ||
	       (underground(b, c.data) && !std::ranges::contains(kReachUnderground, e));
}

// The screen a move meets at `target`: its side's Reflect for a physical move, Light Screen for a special one.
Screened screenedAt(const BattleState &s, std::uint8_t target, const Move &m) {
	if (m.kind == MoveKind::Status) {
		return Screened::None;
	}
	return screensAt(s, target)[m.kind == MoveKind::Physical ? kReflect : kLightScreen];
}

// Jump Kick's crash on a miss: the user loses half the damage the hit would have dealt, at most half the
// target's maximum HP; at a target its type cannot touch, half the target's maximum HP. No pass
// (battle-moves.md, Jump Kick).
Result<void> crashed(Context &c, std::uint8_t target, Action &a, std::uint8_t random) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who], &foe = s.battlers[target];
	if (self.ability == Ability::MagicGuard || self.ability == Ability::Reckless) {
		return fail("battle: Jump Kick's crash with Magic Guard or Reckless is not measured");
	}
	if (screenedAt(s, target, c.move) != Screened::None) {
		return fail("battle: Jump Kick's crash at a side with a screen is not measured");
	}
	const std::uint16_t most = foe.maxHp / kCrashShare;
	if (unhurt(c.move, foe, c.data.types)) {
		a.recoiled = most;
	} else {
		auto d = damage(self, foe, c.move, c.data.types, a.critical, random, false, Screened::None,
		                Weather::None, gendersOf(self, foe, c.data));
		if (!d) {
			return std::unexpected(d.error());
		}
		a.recoiled = std::min<std::uint16_t>(*d / kCrashShare, most);
	}
	// A crash may knock its user out (battle-moves.md, Jump Kick).
	a.recoiled = std::min(a.recoiled, self.hp);
	self.hp = static_cast<std::uint16_t>(self.hp - a.recoiled);
	c.turn.actions.push_back(a);
	return knockedOut(s, c.who, c.data, c.turn);
}

// Whether a move that reaches more than one battler hits `target`: a standing foe, or for Discharge's field any
// standing battler but the user (battle-doubles.md, Double battles: spread moves; Discharge).
bool reaches(const BattleState &s, std::uint8_t who, std::uint8_t target, const Move &m) {
	const bool foe = target % 2 != who % 2;
	return standing(s, target) && target != who && (foe || m.target == Target::AllOthers);
}

// The double battle's 3/4, counted at each hit: for both foes while the target's partner stands; for every
// battler but the user while at least 2 battlers other than the target stand, the user counted
// (battle-doubles.md, Discharge).
bool spreadHit(const BattleState &s, std::uint8_t who, std::uint8_t target, const Move &m) {
	constexpr int kOthersForSpread = 2;
	if (m.target == Target::BothFoes) {
		return standing(s, static_cast<std::uint8_t>(target ^ 2));
	}
	if (m.target != Target::AllOthers) {
		return false;
	}
	int others = 0;
	for (std::uint8_t b = 0; b < s.count; ++b) {
		others += b != target && (b == who || standing(s, b)) ? 1 : 0;
	}
	return others >= kOthersForSpread;
}

// One target of a damaging move: the critical, random factor and accuracy draws, the damage, drain or recoil,
// the chance, and a pass after a hit (battle.md, A move's draws; battle-doubles.md, Double battles: passes).
// A single battle plays a hit on a target its type cannot touch, with no pass after.
// Brick Break's break (battle-moves.md, Brick Break): after its accuracy test passes at a standing target, even
// one of a type it cannot touch, and before the damage, the target side's Reflect and Light Screen both end, with
// no draw. A miss leaves them.
void breakScreens(Context &c, std::uint8_t target, const Action &a) {
	BattleState &s = c.state;
	if (!a.hit || s.battlers[target].hp == 0) {
		return;
	}
	s.screens[target % kSides] = {};
}

// The ability that takes a move's type: a Water move with power, or any Electric move from another battler.
// Mold Breaker and Normalize in the user leave the move as it is.
struct Absorber {
	Ability ability;
	Type type;
	bool needsPower;
};
constexpr std::array kAbsorbers{Absorber{Ability::WaterAbsorb, Type::Water, true},
                                Absorber{Ability::VoltAbsorb, Type::Electric, false}};

bool absorb(Context &c, std::uint8_t target, Action &a) {
	BattleState &s = c.state;
	const Battler &self = s.battlers[c.who];
	Battler &foe = s.battlers[target];
	if (!a.hit || target == c.who || self.ability == Ability::MoldBreaker || self.ability == Ability::Normalize) {
		return false;
	}
	const auto *row = std::ranges::find_if(kAbsorbers, [&](const Absorber &r) {
		return foe.ability == r.ability && c.move.type == raw(r.type) && (!r.needsPower || c.move.power != 0);
	});
	if (row == kAbsorbers.end()) {
		return false;
	}
	const auto heal = static_cast<std::uint16_t>(std::max(foe.maxHp / kAbsorbShare, 1));
	a.absorbed = static_cast<std::uint16_t>(std::min<int>(heal, foe.maxHp - foe.hp));
	foe.hp = static_cast<std::uint16_t>(foe.hp + a.absorbed);
	a.hit = false;
	return true;
}

Result<void> hitOne(Context &c, std::uint8_t target) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who], &foe = s.battlers[target];
	const Move &m = c.move;
	if (m.type == Type::Electric && foe.ability == Ability::MotorDrive) {
		return fail(std::format("battle: an Electric move at ability {} is not measured", foe.ability));
	}
	Action a = actionOf(c, target);
	if (s.criticals) {
		auto critical = criticalHit(s, c.who, target, m, c.reached++);
		if (!critical) {
			return std::unexpected(critical.error());
		}
		a.critical = *critical;
	}
	// Spit Up has no random factor and so no draw for it (battle-moves.md, Stockpile, Spit Up and Swallow).
	const std::uint8_t random = m.effect == Effect::SpitUp ? kRandomTop : randomFactor(s);
	if (aloft(c, target, m)) {
		if (unguarded(c, target)) {
			return fail("battle: No Guard at a battler in the air or underground is not measured");
		}
		s.rng.next();  // in the air: the accuracy draw is made, and the move misses (battle-moves.md, Bounce)
		a.hit = false;
	} else if (m.effect == Effect::NeverMiss || m.effect == Effect::VitalThrow) {
		a.hit = !shielded(c, target, m);  // no accuracy draw (battle-moves.md, Swift; Vital Throw)
	} else {
		auto hit = aimHits(c, target, m);
		if (!hit) {
			return std::unexpected(hit.error());
		}
		a.hit = *hit;
	}
	if (!a.hit && m.effect == Effect::CrashOnMiss) {
		return crashed(c, target, a, random);
	}
	if (absorb(c, target, a)) {
		c.turn.actions.push_back(a);
		return {};
	}
	if (m.effect == Effect::BrickBreak) {
		if (s.count == kDoubleCount) {
			return fail("battle: Brick Break in a double battle is not measured");
		}
		breakScreens(c, target, a);
	}
	if (a.hit && unhurt(m, foe, c.data.types) && m.effect == Effect::CrashOnMiss) {
		return crashed(c, target, a, random);
	}
	if (a.hit && unhurt(m, foe, c.data.types)) {
		// Magnet Rise's immunity is measured with a chance and in a double battle (battle-moves.md, Magnet
		// Rise).
		if (!lifted(m, foe) && s.count == 4) {
			return untouchable(c, target);
		}
		c.turn.actions.push_back(a);
		return {};
	}
	if (a.hit) {
		const bool spread = spreadHit(s, c.who, target, m);
		auto struck = poweredAt(c, target);
		if (!struck) {
			return std::unexpected(struck.error());
		}
		const Battler hit = braced(s, target);
		auto d = damage(self, hit, *struck, c.data.types, a.critical, random, spread,
		                screenedAt(s, target, *struck), weatherAt(s), gendersOf(self, hit, c.data));
		if (!d) {
			return std::unexpected(d.error());
		}
		a.damage = taken(c, target, *d);
		strike(c, target, a.damage);
		if (auto r = afterHit(c, target, a); !r) {
			return r;
		}
		if (auto r = secondary(c, target, a); !r) {
			return r;
		}
		if (auto r = touched(c, target, a); !r) {
			return r;
		}
		if (auto r = fainted(c, target); !r) {
			return r;
		}
		pass(s);
	}
	c.turn.actions.push_back(a);
	return {};
}

}  // namespace pt::sim::battle
