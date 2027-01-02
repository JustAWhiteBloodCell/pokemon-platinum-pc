#include "sim/battle/held_acts.h"
#include "sim/battle/turn_internal.h"
#include "sim/battle/cures.h"

#include <algorithm>
#include <array>
#include <format>
#include <utility>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

}  // namespace

constexpr std::array<std::uint8_t, 4> kInOrder{0, 1, 2, 3};
// The four draws as a turn opens, after the choices (battle.md, Turn order), which the next turn's order reads.

void opening(BattleState &state) {
	for (std::uint16_t &draw : state.claw) {
		draw = static_cast<std::uint16_t>(state.rng.next());
	}
}

// The opening of a turn whose first action is not a move: the opening draws and the sort before that action, which
// draws at a speed tie (battle.md, An action that is not a move). The sort after the choices compares no such pair.
void openAction(BattleState &state, HoldTable holds) {
	opening(state);
	(void)sortBySpeed(state, holds);
}

// A single battle ends when a battler faints: its move's pass is one draw for the one left standing (battle.md,
// Fainting). A bonded foe's victim falls after the pass (battle-moves.md, Destiny Bond).
bool faintEnds(BattleState &state, const Turn &turn) {
	if (state.count != 2 || (standing(state, 0) && standing(state, 1))) {
		return false;
	}
	if (turn.bonded[0] || turn.bonded[1]) {
		state.rng.next();
	} else if (!turn.orbed[0] && !turn.orbed[1]) {
		passFallen(state);
	}
	state.over = true;
	return true;
}

// Whether a single battle's faint ends it: a fallen side has no member to send in. The game then starts its end with
// no draw past the faint's own (battle.md, The battle's end).
bool battleEnds(const BattleState &state) {
	const bool lost = !standing(state, 0) && state.playerReserves == 0;
	const bool won = !standing(state, 1) && (state.kind != Kind::Trainer || state.reserves == 0);
	return lost || won;
}

// The other's move once the first mover has knocked itself out: at no target, its PP spent, no draw (battle.md, Confusion).
void moveAtNothing(BattleState &state, std::uint8_t who, const Choice &choice, Turn &turn) {
	Battler &self = state.battlers[who];
	if (choice.slot < self.pp.size()) {  // not Struggle; the PP comes off the first slot holding the move
		const auto at = std::ranges::distance(self.moves.begin(), std::ranges::find(self.moves, self.moves[choice.slot]));
		std::uint8_t &pp = self.pp[static_cast<std::size_t>(at)];
		pp -= std::min<std::uint8_t>(pp, 1);
	}
	turn.actions.push_back({.battler = who, .slot = choice.slot, .move = moveIn(self, choice.slot)});
}

// Battler `who`'s move, or with playing on what is played in its place (play_on.h): at least its PP is spent.
Result<void> acts(BattleState &state, std::uint8_t who, const Choice &choice, const Data &data,
                  const std::array<std::uint8_t, 4> &order, Turn &turn) {
	return orLess(
		state, turn, data, [&](const Data &by) { return act(state, who, choice, by, order, turn); },
		[&] {  // a lock of a move over turns ends, as the plain data has no such move
			state.battlers[who].condition &= ~(kBideLock | kBideTurns | kUproarTurns | kRampageTurns | kRecharging);
			state.battlers[who].moveEffects &= ~(kInAir | kUnderground | kUnderwater | kVanished);
			state.rolls[who] = 0;
		},
		[&] {
			moveAtNothing(state, who, choice, turn);
			pass(state);
		});
}

// Whether the move in `slot` is Rage, which keeps the user's rage (battle-moves.md, Rage).
bool usesRage(const Battler &b, std::uint8_t slot, const Data &data) {
	const std::uint16_t move = moveIn(b, slot);
	return move < data.moves.size() && data.moves[move].effect == raw(Effect::Rage);
}

// The move last used on the trainer's Pokémon, missed or not, until that one's own action ends: the switch-out test
// reads it (battle.md, The trainer's switch-out test). In a double battle, on each battler; `from` is `who`'s first action.
void noteAimed(BattleState &state, std::uint8_t who, std::size_t from, const Turn &turn) {
	if (state.count != kSides) {
		state.aimedLast[who] = 0;
		for (std::size_t i = from; i < turn.actions.size(); ++i) {
			const Action &a = turn.actions[i];
			if (a.battler == who && a.target != who && a.target < state.count) {
				state.aimedLast[a.target] = a.move;
				state.aimedLastBy[a.target] = who;
			}
		}
		return;
	}
	if (who == 1) {
		state.lastMove = 0;
		state.lastMoveUnknown = false;
	} else if (!turn.actions.empty() && turn.actions.back().battler == who) {
		state.lastMove = turn.actions.back().move;
		state.lastMoveUnknown = false;
	}
}

// A single battle's one move of the turn, after an action that is not a move: the move, then the turn's end as after
// any move (battle.md, An action that is not a move), one draw after a faint.
Result<void> alone(BattleState &state, std::uint8_t who, std::uint8_t slot, const Data &data, Turn &turn) {
	if (flees(state, who)) {
		turn.foeFled = leaves(state);
		return turn.foeFled ? Result<void>{} : closeTurn(state, data, turn);
	}
	eatCures(state, data, turn);
	const std::size_t from = turn.actions.size();
	Battler &self = state.battlers[who];
	if ((self.condition & kRaging) != 0 && !usesRage(self, slot, data)) {
		self.condition = 0;  // as in a turn of moves: the choice keeps only the rage bit, and the action drops it
	}
	turn.left[who] = 1;  // the other side's action is done, so its own is the turn's last
	const auto order = sortBySpeed(state, data.holds);
	const Choice aimed{.slot = slot, .target = static_cast<std::uint8_t>(1 - who)};
	if (auto r = acts(state, who, aimed, data, order, turn); !r) {
		return r;
	}
	if (auto r = afterMove(state, who, from, data, turn); !r) {
		return r;
	}
	noteAimed(state, who, from, turn);
	if (!faintEnds(state, turn)) {
		return closeTurn(state, data, turn);
	}
	return closeFallen(state, data, turn);
}

// Battler `b`'s state the engine plays: an ability it plays (battle.md, Abilities), a held item it plays, and only the statuses and conditions measured.
Result<void> playable(const Battler &b, const Data &data, bool doubles) {
	if (!abilityPlayed(b, doubles)) {
		return fail(std::format("battle: ability {} is not played (species {})", b.ability, b.species));
	}
	if (!holdPlayed(b.item, data)) {
		return fail(std::format("battle: held items are not played (species {} holds item {})", b.species, b.item));
	}
	if ((b.status & ~(kParalysed | kSleepTurns | kPoisoned | kBurned | kFreezeBit | kBadlyPoisoned | kToxicCounter)) != 0 ||
	    (b.status != 0 && b.ability == Ability::QuickFeet)) {
		return fail(std::format("battle: status {:#x} of species {} with ability {} is not played", b.status, b.species,
		                        b.ability));
	}
	constexpr std::uint32_t kPlayedConditions = kConfusionTurns | kCurled | kTrapTurns | kBideLock | kBideTurns | kHeld |
	                                            kIdentified | kFocused | kRecharging | kCursed | kRaging |
	                                            kUproarTurns | kRampageTurns | kInfatuation | kDestinyBond |
	                                            kSubstitute | kTormented;
	if ((b.condition & ~kPlayedConditions) != 0) {
		return fail(std::format("battle: condition {:#x} of species {} is not played", b.condition, b.species));
	}
	if ((b.moveEffects & ~(kImprisoning | kImprisonSeen | kMagnetRisen | kMudSport | kWaterSport | kAquaRing |
	                       kRooted | kMinimized | kCharged | kSeeded | kSeeder | kInAir | kUnderground | kUnderwater |
	                       kVanished | kDrowsy | kEmbargoed | kHealBlocked | kTypeChanged | kPerishing | kMiracleEyed | kAbilityOut | kGrudging)) != 0) {
		return fail(std::format("battle: move effects {:#x} of species {} are not played", b.moveEffects, b.species));
	}
	if ((b.counters & ~(kRiseTurns | kMimicked | kEmbargoTurns | kHealBlockTurns | kAgainTimes | kAimed)) != 0) {
		return fail(std::format("battle: counters {:#x} of species {} are not played", b.counters, b.species));
	}
	return {};
}

// The target of a battler that is not asked: itself in Bide's turns; while recharging, the foe across, as the
// recharge move takes a foe and the turn is spent before it aims (battle-moves.md, Recharge); in Rollout's
// chain, an uproar and the second turn of Bounce or Dig, its last choice's (battle-moves.md, Rollout; Uproar;
// Bounce).
std::uint8_t lockedTarget(const BattleState &s, std::uint8_t who) {
	const Battler &b = s.battlers[who];
	if (s.rolls[who] != 0 || (b.condition & (kUproarTurns | kChargeLock)) != 0) {
		return s.aimedAt[who];
	}
	if ((b.condition & kRampageTurns) != 0) {
		// the one foe of a single battle, or a double battle's last choice (battle-moves.md, Petal Dance)
		return s.count == kDoubleCount ? s.aimedAt[who] : static_cast<std::uint8_t>(who ^ 1);
	}
	return (b.condition & kRecharging) != 0 ? static_cast<std::uint8_t>(who ^ 1) : who;
}

// The move of battler `b`'s choice, if the engine plays it there: a slot with PP (or Bide's, on its later turns), aimed
// at a foe when the move takes one.
Result<const Move *> checked(const BattleState &s, std::uint8_t b, const Choice &c, const Data &data) {
	const Battler &self = s.battlers[b];
	if (c.slot == kStruggleSlot && (moveBars(s, b, data).none || data.playOn)) {
		return moveOf(data, raw(MoveId::Struggle));
	}
	const bool biding = lockedSlot(self, data) == c.slot;  // Bide's later turns or a recharge: PP not needed
	const std::uint16_t id = c.slot < self.moves.size() ? moveIn(self, c.slot) : std::uint16_t{0};
	const auto found = moveOf(data, id);
	if (!found || (self.pp[c.slot] == 0 && !biding)) {
		return fail(std::format("battle: battler {} has no usable move in slot {}", b, c.slot));
	}
	if (auto p = played(id, data); !p && !past(data, p.error())) {
		return std::unexpected(p.error());
	}
	const Move &move = **found;
	if (const auto bar = moveBars(s, b, data).of[c.slot]; bar && *bar != MoveBar::Spent) {
		constexpr std::array kBars{"Disable", "Torment", "Taunt", "Imprison", "Heal Block", "a Choice item"};
		return fail(std::format("battle: battler {}'s move in slot {} is barred by {}", b, c.slot, kBars[std::to_underlying(*bar)]));
	}
	if (s.encored[b] != 0 && c.slot != s.encoreSlot[b]) {
		return fail(std::format("battle: battler {} is held by Encore to slot {}, not {}", b, s.encoreSlot[b], c.slot));
	}
	if (selfAimed(self, move) && c.target == b) {
		return &move;
	}
	if (move.target == Target::Chosen && (c.target >= s.count || c.target % 2 == b % 2)) {
		return fail(std::format("battle: battler {} aims at battler {}, not a foe; not measured", b, c.target));
	}
	return &move;
}

// Whether some slot of battler `b` may be chosen: not each is empty, spent or barred.
bool anyAllowed(const BattleState &s, std::uint8_t b, const Data &data) {
	for (std::uint8_t slot = 0; slot < s.battlers[b].moves.size(); ++slot) {
		if (checked(s, b, {.slot = slot, .target = static_cast<std::uint8_t>(b ^ 1)}, data)) {
			return true;
		}
	}
	return false;
}

// A player's battler's slot: Struggle with no move left, whatever was chosen (battle-moves.md, Struggle), or
// with playing on when each slot is barred.
std::uint8_t playerSlot(const BattleState &s, std::uint8_t b, std::uint8_t slot, const Data &data) {
	return moveBars(s, b, data).none || (data.playOn && !anyAllowed(s, b, data)) ? kStruggleSlot : slot;
}

// The slot of an AI battler, or of one held to a move: with playing on, one that is barred gives way to the first that
// is not, or to Struggle.
std::uint8_t allowed(const BattleState &s, std::uint8_t b, const Choice &c, const Data &data) {
	if (!data.playOn || c.slot == kStruggleSlot || checked(s, b, c, data)) {
		return c.slot;
	}
	for (std::uint8_t slot = 0; slot < s.battlers[b].moves.size(); ++slot) {
		if (checked(s, b, {.slot = slot, .target = c.target}, data)) {
			return slot;
		}
	}
	return kStruggleSlot;
}

// The battlers sorted by speed (battle.md, Turn order; battle-doubles.md, Double battles: sorting by speed):
// from 0, 1, ..., every pair i < j in turn; the later goes first when it stands and the earlier has fainted,
// or else at a higher priority, or else when it is faster, and an exact tie between two standing or two
// fainted battlers draws, the later first on an odd draw. `priority` empty: by speed alone. Battlers past the
// battle's count keep their places. Items and switches come before moves, and a pair with two different acts is not
// compared (battle-doubles.md, The foes' bag items). Of two at one priority, one whose Quick Claw acts goes first,
// in every sort until the next opening draws; then one with Stall goes after the others, and a Lagging Tail holder after
// both (battle-moves.md, Held items).
std::array<std::uint8_t, 4> sortForTurn(BattleState &state, const std::array<int, 4> &priority,
                                        const std::array<Act, 4> &acts, HoldTable holds) {
	noteSpeeds(state, holds);
	std::array<std::uint8_t, 4> order = kInOrder;
	std::ranges::stable_partition(order, [&](std::uint8_t b) { return acts[b] != Act::Move; });
	const auto clawed = [&](std::uint8_t b) { return goesFirst(state.battlers[b], heldBy(state.battlers[b], holds), state.claw[b]); };
	enum class Lag : std::uint8_t { None, Stall, Tail };
	const auto lag = [&](std::uint8_t b) {
		const Battler &self = state.battlers[b];
		return heldBy(self, holds).effect == HoldEffect::LaggingTail ? Lag::Tail : self.ability == Ability::Stall ? Lag::Stall : Lag::None;
	};
	for (std::size_t i = 0; i < state.count; ++i) {
		for (std::size_t j = i + 1; j < state.count; ++j) {
			const std::uint8_t a = order[i], c = order[j];
			if (acts[a] != acts[c]) {
				continue;
			}
			const bool aUp = standing(state, a), cUp = standing(state, c);
			const std::uint32_t sa = turnSpeed(state, a, holds), sc = turnSpeed(state, c, holds);
			if (aUp != cUp) {
				if (cUp) {
					std::swap(order[i], order[j]);
				}
			} else if (priority[c] != priority[a]) {
				if (priority[c] > priority[a]) {
					std::swap(order[i], order[j]);
				}
			} else if (clawed(c) != clawed(a)) {
				if (clawed(c)) {
					std::swap(order[i], order[j]);  // with no draw at a tie
				}
			} else if (lag(c) != lag(a)) {
				if (lag(a) > lag(c)) {
					std::swap(order[i], order[j]);
				}
			} else if (sc != sa && lag(a) != Lag::None) {
				if (sc < sa) {
					std::swap(order[i], order[j]);  // of two that lag, the slower first
				}
			} else if (sc > sa || (sc == sa && (state.rng.next() & 1) != 0)) {
				std::swap(order[i], order[j]);
			}
		}
	}
	return order;
}

Result<void> fight(BattleState &state, const std::array<Choice, 4> &choice, const Data &data, Turn &turn,
                   const PlayerActs &instead, const TrainerSwaps &trainerSwaps) {
	for (std::size_t b = 0; b < turn.opened.size(); ++b) {
		turn.opened[b] = state.battlers[b].hp;
	}
	std::array<int, 4> priority{};
	std::array<bool, 4> beforeMoves{};
	std::array<Act, 4> kinds{};
	for (std::uint8_t b = 0; b < state.count; ++b) {
		beforeMoves[b] = turn.trainerItem[b] != 0 || trainerSwaps[b] || actsForMove(instead, b);
		const bool leaves = trainerSwaps[b] || swapOf(instead.swaps, b) != nullptr;
		kinds[b] = leaves ? Act::Switch : beforeMoves[b] ? Act::Item : Act::Move;
		if (standing(state, b) && !beforeMoves[b]) {
			auto m = checked(state, b, choice[b], data);
			if (!m) {
				return std::unexpected(m.error());
			}
			priority[b] = (*m)->priority;
		}
	}
	for (std::uint8_t b = 0; b < state.count; ++b) {
		state.aimedAt[b] = choice[b].target;
		// A raging battler that chose another move keeps only the rage bit of its condition word: the game's AND
		// wipes the others (battle-moves.md, Rage). The bit itself goes as it acts.
		Battler &x = state.battlers[b];
		if ((x.condition & kRaging) != 0 && !usesRage(x, choice[b].slot, data)) {
			x.condition &= kRaging;
		}
	}
	const auto order = sortForTurn(state, priority, kinds, data.holds);
	std::array<bool, 4> clawed{};
	for (std::uint8_t b = 0; b < state.count; ++b) {
		clawed[b] = kinds[b] == Act::Move && goesFirst(state.battlers[b], heldBy(state.battlers[b], data.holds), state.claw[b]);
	}
	opening(state);
	// The battlers with an action as the turn's moves start, and those still to act (battle-moves.md, Protect
	// and Detect).
	std::array<bool, 4> acting{}, pursued{};
	std::uint8_t left = 0;
	for (std::uint8_t b = 0; b < state.count; ++b) {
		turn.pending[b] = standing(state, b) && !beforeMoves[b] ? moveIn(state.battlers[b], choice[b].slot) : std::uint16_t{0};
		acting[b] = standing(state, b);
		left = static_cast<std::uint8_t>(left + (acting[b] ? 1 : 0));
	}
	for (std::uint8_t i = 0; i < state.count; ++i) {
		const std::uint8_t who = order[i];
		if (i > 0) {
			eatCures(state, data, turn);  // after an action that was no move
		}
		turn.pending[who] = 0;
		turn.left[who] = left;
		left = static_cast<std::uint8_t>(left - (acting[who] ? 1 : 0));
		const auto speedOrder = sortBySpeed(state, data.holds);
		if (!standing(state, who)) {
			// a battler down still reaches the move's end (battle-doubles.md, Double battles: a whole turn)
			pass(state);
			continue;
		}
		if (actsForMove(instead, who)) {
			if (swapOf(instead.swaps, who) != nullptr) {
				if (auto r = pursueLeaver(state, who, choice, data, turn, pursued); !r) {
					return r;
				}
			}
			const auto goesOn = playInstead(state, who, instead, data, turn);
			if (!goesOn) {
				return std::unexpected(goesOn.error());
			}
			if (!*goesOn) {
				return {};
			}
			continue;
		}
		if (pursued[who] || turn.driven[who]) {
			pass(state);
			continue;
		}
		if (trainerSwaps[who]) {
			if (auto r = pursueLeaver(state, who, choice, data, turn, pursued); !r) {
				return r;
			}
			turn.switchedIn[who] = benchOf(state, who).place[*trainerSwaps[who]];
			turn.switchOrder.push_back(who);
			swapIn(state, who, *trainerSwaps[who], data);
			if (auto r = landOn(state, who, data); !r) {
				return r;
			}
			arrivalPass(state, data);  // as the player's
			continue;
		}
		if (beforeMoves[who]) {
			const Battler before = state.battlers[who];
			if (auto r = useItem(state.battlers[who], turn.trainerItem[who], data); !r && !past(data, r.error())) {
				return r;
			}
			turn.aids.push_back(aidOf(who, before, state.battlers[who], turn.trainerItem[who], data));
			itemPick(state);
			pass(state);
			continue;
		}
		if (flees(state, who)) {
			turn.foeFled = leaves(state);
			if (turn.foeFled) {
				return {};
			}
			continue;
		}
		// Rage's mark goes as a battler that chose another move acts (battle-moves.md, Rage).
		const std::uint16_t chosen = moveIn(state.battlers[who], choice[who].slot);
		if (!usesRage(state.battlers[who], choice[who].slot, data)) {
			state.battlers[who].condition &= ~kRaging;
		}
		if (clawed[who]) {
			const bool eaten = heldBy(state.battlers[who], data.holds).effect == HoldEffect::Custap;
			tellHeld(turn, {.kind = eaten ? HeldNote::Kind::Hastens : HeldNote::Kind::GoesFirst, .battler = who, .item = state.battlers[who].item});
			spendCustap(state, who, data);
		}
		const std::size_t from = turn.actions.size();
		if (auto r = acts(state, who, choice[who], data, speedOrder, turn); !r) {
			return r;
		}
		if (auto r = afterMove(state, who, from, data, turn); !r) {
			return r;
		}
		noteAimed(state, who, from, turn);
		if (state.ran) {
			state.turns += 1;  // a move ended the battle: no more draws (battle-moves.md, Roar and Whirlwind)
			return {};
		}
		if (faintEnds(state, turn)) {
			const bool ends = battleEnds(state);
			const std::uint8_t other = order[1];
			const Battler &mover = state.battlers[other];
			const std::uint16_t laid = choice[other].slot < mover.moves.size() ? data.moves[mover.moves[choice[other].slot]].effect : std::uint16_t{0};
			if (i == 0 && turn.hurtItself[who] && (laid == Effect::ToxicSpikes || laid == Effect::Spikes)) {
				// A layer goes on at the side of a target that is down, with a draw more as it takes (battle-moves-3.md).
				const bool plain = laid == Effect::Spikes;
				if ((plain ? state.spikes : state.toxicSpikes)[(other + 1u) % kSides] < (plain ? kSpikesMost : kToxicSpikesMost)) {
					state.rng.next();
				}
				if (auto r = acts(state, other, choice[other], data, speedOrder, turn); !r) {
					return r;
				}
			} else if (i == 0 && turn.hurtItself[who]) {
				moveAtNothing(state, other, choice[other], turn);
			} else if (i == 0 && !ends && turn.orbed[who] && choice[other].slot < mover.moves.size() &&
			           data.moves[mover.moves[choice[other].slot]].target == Target::User) {
				// A Life Orb's holder is down and the other's move needs no target: it is played, and passes after it.
				if (auto r = acts(state, other, choice[other], data, speedOrder, turn); !r) {
					return r;
				}
				passFallen(state);
				passFallen(state);
			} else if (i == 0) {
				if (!ends) {
					passFallen(state);  // the fainted side's action, not made
				}
				// A first mover down by its own Memento or Self-Destruct (battle-moves.md, those sections; Recoil) or
				// by its recoil, its Curse or a touch in a battle that goes on leaves the other's PP spent; one down
				// by its crash does not.
				constexpr std::array kSpending{raw(Effect::Memento), raw(Effect::Selfdestruct)};
				constexpr std::array kRecoiling{raw(Effect::Recoil), raw(Effect::RecoilThird), raw(Effect::HeadSmash),
				                                raw(Effect::FlareBlitz), raw(Effect::Curse)};
				const bool touched = !turn.touchLosses.empty() && turn.touchLosses.back().battler == who;
				if (!standing(state, who) && chosen < data.moves.size() &&
				    (std::ranges::contains(kSpending, data.moves[chosen].effect) ||
				     (!ends && (touched || turn.orbed[who] || std::ranges::contains(kRecoiling, data.moves[chosen].effect))))) {
					moveAtNothing(state, other, choice[other], turn);
				}
			}
			return closeFallen(state, data, turn);
		}
		const bool ends = sideOut(state);
		if (ends) {
			state.over = true;  // what the game draws after the last faint is not known
			state.turns += 1;
			return {};
		}
	}
	return closeTurn(state, data, turn);
}

// A single battle's turn before the fight: the run, switch, ball and item, the enemy's choice or the trainer's switch.
// Checks a single battle turn's input; returns the thrown ball's catch value, or 0.
Result<std::uint32_t> admitted(const BattleState &state, const TurnInput &input, const Data &data) {
	if (input.run && state.kind == Kind::Trainer) {
		return fail("battle: running from a trainer battle is not played");
	}
	if (input.ball && (input.run || input.switchTo || state.kind == Kind::Trainer)) {
		return fail("battle: a ball is thrown only alone, in a wild battle");
	}
	const int actions = (input.run ? 1 : 0) + (input.switchTo ? 1 : 0) + (input.ball ? 1 : 0) + (input.heal ? 1 : 0);
	if (actions > 1) {
		return fail("battle: a run, a switch, a ball and an item are each a turn's whole action");
	}
	if (input.heal) {
		const Battler &self = state.battlers[0];
		if (*input.heal > 0 && (self.hp == 0 || self.hp >= self.maxHp)) {
			return fail("battle: an item heals only a fighter that is hurt and standing");
		}
	}
	std::uint32_t value = 0;
	if (input.ball) {
		// The game's bag refuses it, with no draw and no turn (battle-moves-2.md, What misses a hidden battler).
		const Battler &foe = state.battlers[1];
		if (airborne(foe, data) || underground(foe, data) || underwater(foe, data) || vanished(foe, data)) {
			return fail("battle: a ball cannot be aimed at a hidden Pokémon");
		}
		auto v = throwable(state, *input.ball, input.throwAt, data);
		if (!v) {
			return std::unexpected(v.error());
		}
		value = *v;
	}
	if (input.switchTo && staysIn(state, 0, data)) {
		return fail("battle: this battler can't be switched out");
	}
	if (input.switchTo && input.switchTo->hp == 0) {
		return fail("battle: a switch is played only to a Pokémon able to fight");
	}
	if (!input.run && !input.switchTo && !input.ball && !input.heal && !struggles(state.battlers[0]) &&
	    (input.player[0].slot > 3 || !usable(state.battlers[0], input.player[0].slot)) &&
	    playerSlot(state, 0, input.player[0].slot, data) != kStruggleSlot) {
		return fail(std::format("battle: the player's slot {} has no move with PP", input.player[0].slot));
	}
	// A battler in a move's later turns is not asked, so it makes no other action (battle-moves.md, Bide; Recharge).
	if (actions > 0 && lockedSlot(state.battlers[0], data)) {
		return fail("battle: a run, a switch, a ball or an item while a move holds the player's battler");
	}
	for (std::uint8_t i = 0; i < state.count; ++i) {
		const Battler &b = state.battlers[i];
		if (auto r = playable(b, data, false); !r && !past(data, r.error())) {
			return std::unexpected(r.error());
		}
	}
	return value;
}

Result<Turn> stepSingle(BattleState &state, const TurnInput &input, const Data &data) {
	const auto value = admitted(state, input, data);
	if (!value) {
		return std::unexpected(value.error());
	}
	Turn turn;
	turn.foeFell = input.foeFell;
	std::optional<std::size_t> enemySwitch;
	std::optional<std::uint16_t> enemyItem;
	// A battler in Bide's turns, recharging or under Encore is not asked: its AI makes no draw (battle-moves.md, Bide;
	// Recharge; Encore).
	const auto enemyLocked = state.encored[1] != 0 ? std::optional<std::uint8_t>{state.encoreSlot[1]}
	                                               : lockedSlot(state.battlers[1], data);
	state.fleeing = false;
	auto chosen = enemyLocked ? Result<std::uint8_t>(*enemyLocked)
	              : state.roamer ? chooseRoamer(state, data)
	              : state.kind == Kind::Trainer ? chooseTrainer(state, data, &enemySwitch, &enemyItem)
	                                            : chooseEnemy(state, data);
	if (!chosen) {
		return std::unexpected(chosen.error());
	}
	if ((input.switchTo || input.heal) && (enemySwitch || enemyItem) && !input.enemySlot) {
		return bothAct(state, input, enemySwitch, enemyItem, data, std::move(turn));
	}
	if (enemySwitch) {
		if (input.enemySlot) {
			return fail("battle: the trainer's switch out with a forced move is not measured");
		}
		return enemySwitched(state, *enemySwitch, input.player[0].slot, data, std::move(turn));
	}
	if (enemyItem) {
		if (input.enemySlot) {
			return fail("battle: the trainer's item with a forced move is not measured");
		}
		const std::uint8_t mine = playerSlot(state, 0, input.player[0].slot, data);
		return trainerUsed(state, *enemyItem, lockedSlot(state.battlers[0], data).value_or(mine), data,
		                   std::move(turn));
	}
	const std::uint8_t enemySlotChosen = allowed(state, 1, {.slot = *chosen, .target = 0}, data);
	turn.enemyChoice = enemySlotChosen;
	std::uint8_t enemySlot = enemySlotChosen;
	if (input.enemySlot) {
		if (*input.enemySlot > 3 || !usable(state.battlers[1], *input.enemySlot)) {
			return fail(std::format("battle: the enemy has no move with PP in slot {}", *input.enemySlot));
		}
		enemySlot = *input.enemySlot;
		state.fleeing = false;
	}
	if (input.run) {
		return run(state, enemySlot, data, std::move(turn));
	}
	if (input.heal) {
		return healed(state, input, enemySlot, data, std::move(turn));
	}
	if (input.ball) {
		return thrown(state, *input.ball, *value, enemySlot, data, std::move(turn));
	}
	if (input.switchTo) {
		return switched(state, *input.switchTo, enemySlot, data, std::move(turn));
	}
	std::array<Choice, 4> choice{};
	// With no move that has PP, the player's battler struggles whatever it chose (battle-moves.md, Struggle).
	const std::uint8_t mine = playerSlot(state, 0, input.player[0].slot, data);
	const auto locked = lockedSlot(state.battlers[0], data);
	choice[0] = {.slot = locked ? allowed(state, 0, {.slot = *locked, .target = 1}, data) : mine, .target = 1,
	             .passTo = input.player[0].passTo};
	choice[1] = {.slot = enemySlot, .target = 0};
	if (auto r = fight(state, choice, data, turn); !r) {
		return std::unexpected(r.error());
	}
	return turn;
}

// A double battle's turn before the fight: what it does not play, and the enemies' choices.
// The bag item foe `e`'s trainer uses in place of its move (battle-doubles.md, The foes' bag items).
Result<std::optional<std::uint16_t>> foesItem(BattleState &state, std::uint8_t e, const Data &data) {
	if (!state.twoTrainers) {
		return std::nullopt;  // no trainer of battle kind 2 has a bag item, and beside a partner the foes have no bags
	}
	auto item = trainerItem(state, data, e);
	if (!item && past(data, item.error())) {
		return std::nullopt;
	}
	if (item && *item && (state.battlers[e].moveEffects & kEmbargoed) != 0) {
		if (auto r = unmeasured(data, "battle: a trainer's item on a battler under Embargo is not measured"); !r) {
			return std::unexpected(r.error());
		}
	}
	return item;
}

Result<Turn> stepDouble(BattleState &state, const TurnInput &input, const Data &data) {
	if (state.replacing != kNoBattler) {
		return fail(std::format("battle: battler {} waits for a member to come in", state.replacing));
	}
	if (input.switchTo || input.heal || input.enemySlot) {
		return fail("battle: a single battle's action in a double battle");
	}
	const auto ball = admittedItems(state, input, data);
	if (!ball) {
		return std::unexpected(ball.error());
	}
	const PlayerActs instead{.swaps = input.swaps, .uses = input.uses, .run = input.run, .ball = *ball};
	if (auto r = input.run ? admittedRun(state, data) : Result<void>{}; !r) {
		return std::unexpected(r.error());
	}
	if (auto r = admittedSwaps(state, input, data); !r) {
		return std::unexpected(r.error());
	}
	std::uint8_t down = 0;
	for (std::uint8_t b = 0; b < state.count; ++b) {
		if (!standing(state, b)) {
			++down;
		} else if (auto r = playable(state.battlers[b], data, true); !r && !past(data, r.error())) {
			return std::unexpected(r.error());
		}
	}
	if (down > 2) {
		if (auto r = unmeasured(data, "battle: three battlers down is not measured"); !r) {
			return std::unexpected(r.error());
		}
	}
	Turn turn;
	turn.benchHolders = input.benchHolders;
	std::array<Choice, 4> choice{input.player[0], {}, input.player[1], {}};
	for (std::uint8_t b : {std::uint8_t{0}, std::uint8_t{2}}) {
		if (actsForMove(instead, b)) {
			continue;
		}
		if (const auto locked = lockedSlot(state.battlers[b], data)) {
			choice[b] = {.slot = *locked, .target = lockedTarget(state, b)};
			choice[b].slot = allowed(state, b, choice[b], data);
		} else if (state.encored[b] != 0 && standing(state, b)) {
			choice[b].slot = state.encoreSlot[b];  // Encore holds the slot (battle-moves.md, Encore)
			choice[b].slot = allowed(state, b, choice[b], data);
		} else if (standing(state, b)) {
			choice[b].slot = playerSlot(state, b, choice[b].slot, data);
		}
	}
	// Against two trainers every AI battler's switch-out check comes before the first choice (battle-doubles.md, Multi
	// battles: the switch-out check).
	TrainerSwaps trainerSwaps{};
	for (std::uint8_t e : {std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{3}}) {
		const bool chosenByAi = state.multi || (state.twoTrainers && e != 2);
		if (chosenByAi && standing(state, e) && !lockedSlot(state.battlers[e], data) && state.encored[e] == 0) {
			const Lcg before = state.rng;
			if (auto checked = multiSwitchCheck(state, e, data); !checked) {
				if (!past(data, checked.error())) {
					return std::unexpected(checked.error());
				}
				state.rng = before;  // with playing on it stays in
			} else {
				trainerSwaps[e] = *checked;
			}
		}
	}
	// The AI chooses for battlers 1, 2 and 3 in that order; battler 2 is the AI's only in a multi battle (battle.md,
	// Multi battles).
	for (std::uint8_t e : {std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{3}}) {
		const bool partner = e == 2;
		if (!standing(state, e) || (partner && !state.multi) || trainerSwaps[e]) {
			continue;
		}
		if (const auto locked = lockedSlot(state.battlers[e], data)) {
			// Not asked: no AI draw (battle-moves.md, Bide; Recharge).
			choice[e] = {.slot = *locked, .target = lockedTarget(state, e)};
		} else if (state.encored[e] != 0) {
			// Not asked under Encore either (battle-moves.md, Encore).
			choice[e] = {.slot = state.encoreSlot[e], .target = state.aimedAt[e]};
		} else {
			auto item = foesItem(state, e, data);
			if (!item) {
				return std::unexpected(item.error());
			}
			if (*item) {
				turn.trainerItem[e] = **item;
				continue;
			}
			auto c = chooseEnemy(state, e, data);
			if (!c) {
				return std::unexpected(c.error());
			}
			choice[e] = *c;
		}
		choice[e].slot = allowed(state, e, choice[e], data);
		if (partner) {
			turn.partner = choice[e];
		} else {
			turn.enemy[e / 2] = choice[e];
		}
	}
	for (std::size_t place = 0; place < input.treatedAt.size(); ++place) {  // once the foes have chosen
		if (const auto &treated = input.treatedAt[place]) {
			const auto b = static_cast<std::uint8_t>(2 * place);
			turn.aids.push_back(aidOf(b, state.battlers[b], treated->battler, treated->item, data));
			turn.aids.back().guards = treated->mist > state.mist[0];
			state.battlers[b] = treated->battler;
			state.mist[0] = std::max(state.mist[0], treated->mist);
		}
	}
	if (auto r = fight(state, choice, data, turn, instead, trainerSwaps); !r) {
		return std::unexpected(r.error());
	}
	return turn;
}

std::array<std::uint8_t, 4> sortBySpeed(BattleState &state, HoldTable holds) {
	return state.speedOrder = sortForTurn(state, {}, {}, holds);
}

Result<Turn> step(BattleState &live, const TurnInput &input, const Data &data) {
	BattleState state = live;  // a refused turn changes nothing
	if (state.over) {
		return fail("battle: the battle is over");
	}
	state.arrivals = {};
	auto turn = state.marsh ? stepMarsh(state, input, data)
	            : input.marsh ? Result<Turn>(fail("battle: the Great Marsh's menu outside its battle"))
	            : state.count == 2 ? stepSingle(state, input, data)
	                               : stepDouble(state, input, data);
	if (turn) {
		stepEnds(state, *turn);
		live = std::move(state);
	}
	return turn;
}

Result<void> aimed(const BattleState &state, std::uint8_t battler, const Choice &choice, const Data &data) {
	if (battler >= state.count) {
		return fail(std::format("battle: no battler {}", battler));
	}
	if (auto m = checked(state, battler, choice, data); !m) {
		if (data.playOn && !anyAllowed(state, battler, data)) {
			return {};  // it struggles
		}
		return std::unexpected(m.error());
	}
	const bool aimed = choice.slot != kStruggleSlot &&
	                   data.moves[state.battlers[battler].moves[choice.slot]].target == Target::Chosen;
	if (aimed && !standing(state, choice.target)) {
		return fail(std::format("battle: battler {} aims at battler {}, which has fainted", battler, choice.target));
	}
	return {};
}

BattleState begin(Kind kind, const Battler &player, const Battler &enemy, std::uint32_t seed, bool criticals,
                  const Data &data) {
	BattleState s{.kind = kind, .battlers = {player, enemy}, .criticals = criticals};
	battle::seed(s, seed);
	openBattle(s, data);
	return s;
}

}  // namespace pt::sim::battle
