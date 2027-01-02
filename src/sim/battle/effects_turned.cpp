// Move effects: what one battler has, taken or passed on (battle-moves-3.md): Gastro Acid, Snatch, Grudge and Psycho Shift.

#include "sim/battle/effects_internal.h"

#include <array>
#include <cstdint>

namespace pt::sim::battle {

// Gastro Acid (battle-moves-4.md, Gastro Acid): the accuracy draw; it fails at a substitute, Multitype or an ability already put
// out. Else the target has no ability while it is out.
Result<void> playGastroAcid(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &foe = s.battlers[target];
	Action a = actionOf(c, target);
	const auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	a.hit = *hit && !behindSubstitute(s, c.who, target) && foe.ability != Ability::Multitype && (foe.moveEffects & kAbilityOut) == 0;
	if (a.hit) {
		foe.moveEffects |= kAbilityOut;
		giveAbility(s, target, 0);
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Snatch (battle-moves-4.md, Snatch): as Magic Coat, no draw; it fails when its user is the last to act this turn. The next move a
// battler uses on itself this turn is then the user's (`playSnatched`).
Result<void> playSnatch(Context &c) {
	Action a = actionOf(c, c.who);
	a.hit = c.turn.left[c.who] > 1;
	if (a.hit) {
		c.turn.snatching[c.who] = true;
		pass(c.state);
	}
	c.turn.actions.push_back(a);
	pass(c.state);
	return {};
}

// Who takes the move that `c.who` uses: the first in the turn's order that waits for one.
std::optional<std::uint8_t> snatcherOf(const Context &c) {
	if ((c.move.flags & kSnatchable) == 0) {
		return std::nullopt;
	}
	for (const std::uint8_t b : c.speedOrder) {
		if (b < c.state.count && b != c.who && c.turn.snatching[b] && standing(c.state, b)) {
			return b;
		}
	}
	return std::nullopt;
}

// The move of `c.who` played as `by`'s own, with no pass of Snatch's.
Result<void> playSnatched(Context &c, std::uint8_t by) {
	c.turn.snatching[by] = false;
	if (c.state.count == kDoubleCount) {
		return std::unexpected(Error{"battle: a move Snatch takes in a double battle is not measured"});
	}
	Battler &taker = c.state.battlers[by];
	if (c.state.battlers[c.who].ability == Ability::Pressure) {  // its Snatch costs one more
		const auto slot = static_cast<std::size_t>(std::ranges::find(taker.moves, raw(MoveId::Snatch)) - taker.moves.begin());
		if (slot < taker.pp.size() && taker.pp[slot] != 0) {
			taker.pp[slot] -= 1;
		}
	}
	const std::size_t first = c.turn.actions.size();
	Context taken{.state = c.state, .who = by, .choice = c.choice, .move = c.move, .data = c.data, .speedOrder = c.speedOrder,
	              .turn = c.turn, .biding = false, .id = c.id};
	auto played = play(taken, c.move);
	if (first < c.turn.actions.size()) {
		c.turn.actions[first].snatchedFrom = c.who;
	}
	return played;
}

// Grudge (battle-moves-4.md, Grudge): no draw; until the user acts again, the move that fells it loses its PP (`fainted`).
Result<void> playGrudge(Context &c) {
	BattleState &s = c.state;
	Battler &self = s.battlers[c.who];
	Action a = actionOf(c, c.who);
	a.hit = (self.moveEffects & kGrudging) == 0;
	if (a.hit) {
		self.moveEffects |= kGrudging;
		pass(s);
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

// Whether `target` is down with a grudge at the move that felled it: not Struggle, nor one of its own side's.
bool grudges(const Context &c, std::uint8_t target) {
	const Battler &foe = c.state.battlers[target];
	return foe.hp == 0 && (foe.moveEffects & kGrudging) != 0 && target % kSides != c.who % kSides && c.id != raw(MoveId::Struggle);
}

// The chosen slot of `c.who` loses its PP to a grudge.
void emptied(Context &c, bool grudged) {
	Battler &self = c.state.battlers[c.who];
	if (grudged && c.choice.slot < self.pp.size()) {
		self.pp[c.choice.slot] = 0;
	}
}

// Psycho Shift (battle-moves-4.md, Psycho Shift): the accuracy draw; it fails without a status of the user's, at a target with one or
// behind a substitute, or where something keeps the status off. Else the target takes it, with one pass, and the user loses it;
// Synchronize gives it back, bad poison as plain.
Result<void> playPsychoShift(Context &c) {
	BattleState &s = c.state;
	const std::uint8_t target = aimAt(s, c.who, c.choice.target);
	Battler &self = s.battlers[c.who], &foe = s.battlers[target];
	Action a = actionOf(c, target);
	const auto hit = aimHits(c, target, c.move);
	if (!hit) {
		return std::unexpected(hit.error());
	}
	a.hit = *hit && self.status != 0 && foe.status == 0 && !behindSubstitute(s, c.who, target);
	if (a.hit) {
		if ((self.status & kSleepTurns) != 0) {
			return std::unexpected(Error{"battle: Psycho Shift by a battler asleep is not measured"});
		}
		const std::uint32_t status = self.status & ~kToxicCounter;
		a.hit = !guarded(s, target) && reaches(status, foe, weatherAt(s), self.ability == Ability::MoldBreaker);
		if (a.hit) {
			foe.status = status;
			a.inflicted = a.statusTarget = true;
			self.status = 0;
			pass(s);
			passBack(status == kBadlyPoisoned ? kPoisoned : status, self, foe, weatherAt(s));
			} else if (!guarded(s, target) && reaches(status, foe, weatherAt(s), true)) {
			showAbility(s, target);  // the ability alone kept it off, and the AI knows it from now on
		}
	}
	c.turn.actions.push_back(a);
	pass(s);
	return {};
}

}  // namespace pt::sim::battle
