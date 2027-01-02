// What a move came to, kept for the battle's screen alone (docs/design/battle-view.md, Statuses and failures): why it did
// nothing to its target, and the statuses it brought, by itself or by an ability.

#include "sim/battle/effects_internal.h"

#include <algorithm>
#include <array>
#include <span>

namespace pt::sim::battle {

namespace {

// The status a status move gives (battle.md, Paralysis; Burn and poison; battle-moves.md, Toxic; Will-O-Wisp).
struct Giver {
	Effect effect;
	Ailment ailment;
};
constexpr std::array<Giver, 7> kGivers{{{Effect::PutToSleep, Ailment::Sleep}, {Effect::Paralyse, Ailment::Paralysis},
                                        {Effect::Poison, Ailment::Poison}, {Effect::Toxic, Ailment::BadPoison},
                                        {Effect::WillOWisp, Ailment::Burn}, {Effect::Confuse, Ailment::Confusion},
                                        {Effect::TeeterDance, Ailment::Confusion}}};

// The moves whose user must lack HP, or they say so (battle-view.md, Statuses and failures).
constexpr std::array kHealers{Effect::Recover, Effect::MorningSun, Effect::Roost, Effect::Rest};

bool has(const Battler &b, Ailment ailment) {
	switch (ailment) {
	case Ailment::Sleep: return (b.status & kSleepTurns) != 0;
	case Ailment::Poison:
	case Ailment::BadPoison: return (b.status & (kPoisoned | kBadlyPoisoned)) != 0;
	case Ailment::Burn: return (b.status & kBurned) != 0;
	case Ailment::Freeze: return (b.status & kFreezeBit) != 0;
	case Ailment::Paralysis: return (b.status & kParalysed) != 0;
	case Ailment::Confusion: return (b.condition & kConfusionTurns) != 0;
	case Ailment::Love: return (b.condition & kInfatuation) != 0;
	}
	return false;
}

Outcome outcomeOf(const Context &c, Action &a) {
	if (std::ranges::contains(std::array{Outcome::Absorbed, Outcome::Unaffected, Outcome::Kept, Outcome::Ineffective,
	                                     Outcome::MoveIneffective, Outcome::Kindles, Outcome::Sleepless, Outcome::KeptUp}, a.outcome)) {
		if (const auto *kept = std::ranges::find(kGivers, static_cast<Effect>(c.move.effect), &Giver::effect); kept != kGivers.end()) {
			a.has = kept->ailment;
		}
		return a.outcome;
	}
	if (!a.hit && std::ranges::contains(kHealers, static_cast<Effect>(c.move.effect)) &&
	    c.state.battlers[a.battler].hp == c.state.battlers[a.battler].maxHp) {
		return Outcome::Full;
	}
	if (!a.hit) {
		const bool atBoth = c.move.target == raw(Target::BothFoes);
		return c.turn.missed[a.target]            ? (atBoth ? Outcome::Avoided : Outcome::Misses)
		       : shielded(c, a.target, c.move) ? Outcome::Protected
		                                       : Outcome::Fails;
	}
	const auto *giver = std::ranges::find(kGivers, static_cast<Effect>(c.move.effect), &Giver::effect);
	if (giver == kGivers.end() || a.inflicted) {
		return a.outcome;
	}
	if (guarded(c.state, a.target)) {
		return Outcome::Safeguarded;
	}
	if (!has(c.state.battlers[a.target], giver->ailment)) {
		return Outcome::Fails;
	}
	a.has = giver->ailment;
	return Outcome::Already;
}

}  // namespace

Result<void> spent(Context &c) {
	if (!c.turn.actions.empty() && c.turn.actions.back().battler == c.who) {
		c.turn.actions.back().spent = true;
	}
	return knockedOut(c.state, c.who, c.data, c.turn);
}

void noteOutcomes(const Context &c, const std::array<Battler, 4> &before, std::span<Action> actions) {
	for (Action &a : actions) {
		if (a.battler == c.who) {
			a.outcome = outcomeOf(c, a);
		}
		if (a.target >= c.state.count || a.target == a.battler || a.damage == 0) {
			continue;
		}
		const Battler &was = before[a.target], &now = c.state.battlers[a.target], &self = c.state.battlers[c.who];
		if (now.types != was.types && now.ability == Ability::ColorChange && now.hp != 0) {
			a.recoloured = now.types[0];
		}
		const bool grudged = now.hp == 0 && was.hp != 0 && (was.moveEffects & kGrudging) != 0 && c.id != raw(MoveId::Struggle);
		if (grudged && a.target % kSides != c.who % kSides && self.hp != 0 && c.choice.slot < self.moves.size()) {
			a.emptied = self.moves[c.choice.slot];
		}
	}
	for (std::uint8_t b = 0; b < c.state.count; ++b) {
		// The last action that can have brought it: one at the battler, or for the user its last.
		const auto from = std::ranges::find_last_if(actions, [&](const Action &a) { return a.hit && (a.target == b || b == c.who); });
		if (from.empty()) {
			continue;
		}
		Action &a = from.front();
		for (const Ailment ailment : {Ailment::Sleep, Ailment::Poison, Ailment::Burn, Ailment::Freeze, Ailment::Paralysis,
		                              Ailment::Confusion, Ailment::Love}) {
			const Battler &now = c.state.battlers[b];
			if (has(before[b], ailment) || !has(now, ailment) || now.hp == 0) {
				continue;
			}
			const bool badly = ailment == Ailment::Poison && (now.status & kBadlyPoisoned) != 0;
			const bool byMove = a.target == b && (a.paralysedTarget || a.confusedTarget || a.statusTarget || a.inflicted || b == c.who);
			a.given.push_back({.ailment = badly ? Ailment::BadPoison : ailment, .battler = b,
			                   .by = byMove ? kNoBattler : b == c.who ? a.target : c.who});
		}
	}
	// The target's own before what its ability passes back.
	for (Action &a : actions) {
		std::ranges::stable_sort(a.given, {}, [](const Given &g) { return g.by != kNoBattler; });
	}
}

}  // namespace pt::sim::battle
