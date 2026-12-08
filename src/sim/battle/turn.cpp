#include "sim/battle/turn.h"

#include <algorithm>
#include <format>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

using formats::move::Move;
using formats::move::TypeTable;

}  // namespace

namespace {

// The player's run, after the enemy's choice (battle.md, Running).
Result<Turn> run(BattleState &state, std::uint8_t enemySlot, const Data &data, Turn turn) {
	const Battler &self = state.battlers[0], &foe = state.battlers[1];
	if (self.stages[Speed] != neutralStage || foe.stages[Speed] != neutralStage) {
		return fail("battle: running with a speed stage is not measured");
	}
	if (self.speed == foe.speed) {
		return fail("battle: running at equal speeds is not measured");
	}
	BattleState next = state;
	for (int i = 0; i < 4; ++i) {
		next.rng.next();  // the turn's opening draws
	}
	bool away = self.ability == ability::runAway || self.speed > foe.speed;
	if (!away) {
		const std::uint32_t odds = (self.speed * 128u / foe.speed + 30u * next.escapes) & 0xFF;
		away = next.rng.next() % 256 < odds;
		next.escapes += 1;
	}
	if (away) {
		next.over = next.ran = true;
		state = std::move(next);
		return turn;
	}
	next.rng.next();  // a pair after the failed run
	next.rng.next();
	auto r = play(next, 1, enemySlot, data, turn);
	if (!r) {
		return std::unexpected(r.error());
	}
	next.rng.next();  // the turn's closing pair, one draw after a faint
	if (!next.over) {
		next.rng.next();
	}
	next.turns += 1;
	state = std::move(next);
	return turn;
}

}  // namespace

namespace {

// After an action that is not a move (a failed ball, an item): one pair, the enemy's move, the closing pair, as after a
// failed run.
Result<Turn> enemyAlone(BattleState &state, BattleState next, std::uint8_t enemySlot, const Data &data, Turn turn) {
	next.rng.next();
	next.rng.next();
	auto r = play(next, 1, enemySlot, data, turn);
	if (!r) {
		return std::unexpected(r.error());
	}
	next.rng.next();  // the turn's closing pair, one draw after a faint
	if (!next.over) {
		next.rng.next();
	}
	next.turns += 1;
	state = std::move(next);
	return turn;
}

}  // namespace

namespace {

// A ball's catch value, or why it cannot be thrown; checked before the enemy's choice draws.
Result<std::uint32_t> throwable(const BattleState &state, std::uint16_t ball, const Data &data) {
	const Battler &self = state.battlers[0], &foe = state.battlers[1];
	if (self.speed == foe.speed || self.stages[Speed] != neutralStage || foe.stages[Speed] != neutralStage) {
		return fail("battle: a ball at equal speeds or with a speed stage is not measured");
	}
	if (foe.species >= data.species.size()) {
		return fail(std::format("battle: no species {}", foe.species));
	}
	return catchValue(foe, ball, data.species[foe.species].catchRate, 0);
}

}  // namespace

namespace {

// The player's ball, after the enemy's choice (battle.md, Catching): the turn's opening draws, a draw a shake until
// one fails or four pass, then as a failed run.
Result<Turn> thrown(BattleState &state, std::uint16_t ball, std::uint32_t value, std::uint8_t enemySlot,
                    const Data &data, Turn turn) {
	BattleState next = state;
	for (int i = 0; i < 4; ++i) {
		next.rng.next();  // the turn's opening draws
	}
	Turn::Throw t{.ball = ball};
	if (ball != masterBall && value >= 255) {
		t.shakes = 4;
	} else {
		const std::uint16_t below = ball == masterBall ? 0x4103 : shakeThreshold(value);
		while (t.shakes < 4 && next.rng.next() < below) {
			++t.shakes;
		}
	}
	t.caught = ball == masterBall || t.shakes == 4;
	turn.thrown = t;
	if (t.caught) {
		next.over = next.caught = true;
		next.turns += 1;
		state = std::move(next);
		return turn;
	}
	return enemyAlone(state, std::move(next), enemySlot, data, std::move(turn));
}

}  // namespace

namespace {

// An item on the fighter (battle.md, Healing items): healed as it is chosen, then the turn's opening draws and the
// enemy's move alone.
Result<Turn> healed(BattleState &state, std::uint16_t hp, std::uint8_t enemySlot, const Data &data, Turn turn) {
	BattleState next = state;
	Battler &self = next.battlers[0];
	const std::uint16_t given = std::min<std::uint16_t>(hp, static_cast<std::uint16_t>(self.maxHp - self.hp));
	self.hp = static_cast<std::uint16_t>(self.hp + given);
	turn.healed = given;
	for (int i = 0; i < 4; ++i) {
		next.rng.next();  // the turn's opening draws
	}
	return enemyAlone(state, std::move(next), enemySlot, data, std::move(turn));
}

}  // namespace

namespace {

// The player's switch, after the enemy's choice (battle.md, Switching): the newcomer in, one pair, the enemy's move.
Result<Turn> switched(BattleState &state, const Battler &newcomer, std::uint8_t enemySlot, const Data &data, Turn turn) {
	state.lastMoveUnknown = true;
	BattleState next = state;
	for (int i = 0; i < 4; ++i) {
		next.rng.next();  // the turn's opening draws
	}
	next.battlers[0] = newcomer;
	next.battlers[0].stages.fill(neutralStage);
	next.locked = {};  // a lock on or by the one leaving ends (battle.md, Lock-On)
	next.battlers[0].condition = 0;
	next.battlers[1].condition &= ~trapTurns;  // its trapper gone (battle.md, Wrap and Bind)
	next.rng.next();  // the newcomer's ability pass
	next.rng.next();
	auto r = play(next, 1, enemySlot, data, turn);
	if (!r) {
		return std::unexpected(r.error());
	}
	next.rng.next();  // the turn's closing pair, one draw after a faint
	if (!next.over) {
		next.rng.next();
	}
	next.turns += 1;
	state = std::move(next);
	return turn;
}

}  // namespace

namespace {

// The player's move after the reserve `index` comes in, as the player's own switch the other way round (battle.md,
// The trainer's switch out): the turn's opening draws, the newcomer's ability pass, the player's move, the closing pair.
Result<Turn> enemySwitched(BattleState &state, std::size_t index, std::uint8_t playerSlot, const Data &data, Turn turn) {
	BattleState next = state;
	const Battler newcomer = next.reserve[index];
	if (next.battlers[0].speed == next.battlers[1].speed || next.battlers[0].speed == newcomer.speed) {
		return fail("battle: the trainer's switch out at equal speeds is not measured");
	}
	for (int i = 0; i < 4; ++i) {
		next.rng.next();  // the turn's opening draws
	}
	const std::uint8_t member = next.reserveMember[index];
	// The one going out keeps its HP and PP and takes its place again among the reserves, in party order.
	next.reserve[index] = next.battlers[1];
	next.reserve[index].stages.fill(neutralStage);
	next.reserve[index].condition = 0;
	next.reserveMember[index] = next.enemyMember;
	for (std::size_t i = index; i + 1 < next.reserves && next.reserveMember[i] > next.reserveMember[i + 1]; ++i) {
		std::swap(next.reserve[i], next.reserve[i + 1]);
		std::swap(next.reserveMember[i], next.reserveMember[i + 1]);
	}
	for (std::size_t i = index; i > 0 && next.reserveMember[i - 1] > next.reserveMember[i]; --i) {
		std::swap(next.reserve[i], next.reserve[i - 1]);
		std::swap(next.reserveMember[i], next.reserveMember[i - 1]);
	}
	next.battlers[1] = newcomer;
	next.battlers[1].stages.fill(neutralStage);
	next.locked = {};  // a lock on or by the one leaving ends (battle.md, Lock-On)
	next.battlers[1].condition = 0;
	next.battlers[0].condition &= ~trapTurns;  // its trapper gone (battle.md, Wrap and Bind)
	next.enemyMember = member;
	next.lastMove = 0;
	next.lastMoveUnknown = false;
	next.rng.next();  // the newcomer's ability pass
	next.rng.next();
	auto r = play(next, 0, playerSlot, data, turn);
	if (!r) {
		return std::unexpected(r.error());
	}
	if (!turn.actions.empty() && turn.actions.back().battler == 0) {
		next.lastMove = turn.actions.back().move;
	}
	next.rng.next();  // the turn's closing pair, one draw after a faint
	if (!next.over) {
		next.rng.next();
	}
	next.turns += 1;
	turn.enemySwitched = member;
	state = std::move(next);
	return turn;
}

}  // namespace

Result<void> sendIn(BattleState &state, const Battler &newcomer, std::uint8_t side) {
	if (side > 1 || (side == 1 && state.kind != Kind::Trainer) || !state.over || state.ran ||
	    state.battlers[side].hp != 0 || state.battlers[1 - side].hp == 0 || newcomer.hp == 0) {
		return fail("battle: a Pokémon is sent in only after its side's fainted, to one able to fight");
	}
	state.battlers[side] = newcomer;
	state.battlers[side].stages.fill(neutralStage);
	state.locked = {};  // a lock on or by the one leaving ends (battle.md, Lock-On)
	state.battlers[side].condition = 0;
	state.battlers[1 - side].condition &= ~trapTurns;  // its trapper gone (battle.md, Wrap and Bind)
	if (side == 1) {
		state.lastMove = 0;
		state.lastMoveUnknown = false;
	}
	state.over = false;
	state.rng.next();  // its ability pass
	state.rng.next();
	return {};
}

Result<std::uint8_t> sendInNext(BattleState &state, const Data &data) {
	if (state.reserves == 0) {
		return fail("battle: the trainer has no Pokémon left to send in");
	}
	auto picked = state.reserves == 1 ? Result<std::size_t>{0} :
	              nextMember(std::span<const Battler>(state.reserve.data(), state.reserves), state.battlers[1],
	                         state.battlers[0], data);
	if (!picked) {
		return std::unexpected(picked.error());
	}
	const std::size_t at = *picked;
	const std::uint8_t member = state.reserveMember[at];
	BattleState next = state;
	if (auto r = sendIn(next, state.reserve[at], 1); !r) {
		return std::unexpected(r.error());
	}
	for (std::size_t i = at; i + 1 < next.reserves; ++i) {
		next.reserve[i] = next.reserve[i + 1];
		next.reserveMember[i] = next.reserveMember[i + 1];
	}
	next.reserves -= 1;
	next.reserve[next.reserves] = {};
	next.reserveMember[next.reserves] = 0;
	next.enemyMember = member;
	state = std::move(next);
	return member;
}

Result<Turn> step(BattleState &state, const TurnInput &input, const Data &data) {
	if (state.over) {
		return fail("battle: the battle is over");
	}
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
		const Battler &self = state.battlers[0], &foe = state.battlers[1];
		if (self.speed == foe.speed || self.stages[Speed] != neutralStage || foe.stages[Speed] != neutralStage) {
			return fail("battle: an item at equal speeds or with a speed stage is not measured");
		}
		if (*input.heal > 0 && (self.hp == 0 || self.hp >= self.maxHp)) {
			return fail("battle: an item heals only a fighter that is hurt and standing");
		}
	}
	std::uint32_t value = 0;
	if (input.ball) {
		auto v = throwable(state, *input.ball, data);
		if (!v) {
			return std::unexpected(v.error());
		}
		value = *v;
	}
	if (input.switchTo && (input.run || state.kind == Kind::Trainer || input.switchTo->hp == 0)) {
		return fail("battle: a switch is played only alone, in a wild battle, to a Pokémon able to fight");
	}
	if (!input.run && !input.switchTo && !input.ball && !input.heal && (input.playerSlot > 3 || !usable(state.battlers[0], input.playerSlot))) {
		return fail(std::format("battle: the player's slot {} has no move with PP", input.playerSlot));
	}
	for (const Battler &b : state.battlers) {
		if (b.item != 0) {
			return fail(std::format("battle: held items are not played (species {} holds item {})", b.species, b.item));
		}
		if ((b.status & ~(paralysed | sleepTurns | poisoned | burned | freezeBit)) != 0 ||
		    (b.status != 0 && (b.ability == ability::quickFeet || b.ability == ability::magicGuard))) {
			return fail(std::format("battle: status {:#x} of species {} with ability {} is not played", b.status,
			                        b.species, b.ability));
		}
		if ((b.condition & ~(confusionTurns | curled | trapTurns | bideLock | bideTurns)) != 0) {
			return fail(std::format("battle: condition {:#x} of species {} is not played", b.condition, b.species));
		}
		if ((b.status != 0 || b.condition != 0) && actions > 0) {
			return fail("battle: a run, a switch, a ball or an item with a status condition is not measured");
		}
	}
	Turn turn;
	std::optional<std::size_t> enemySwitch;
	// A battler in Bide's turns is not asked: its AI makes no draw (battle.md, Bide).
	const auto enemyLocked = bideSlot(state.battlers[1], data);
	auto chosen = enemyLocked ? Result<std::uint8_t>(*enemyLocked)
	              : state.kind == Kind::Trainer ? chooseTrainer(state, data, &enemySwitch)
	                                            : chooseEnemy(state, data);
	if (!chosen) {
		return std::unexpected(chosen.error());
	}
	if (enemySwitch) {
		if (input.enemySlot || input.run || input.switchTo || input.ball || input.heal) {
			return fail("battle: the trainer's switch out with a forced move or the player's run, switch, ball or item "
			            "is not measured");
		}
		return enemySwitched(state, *enemySwitch, input.playerSlot, data, std::move(turn));
	}
	turn.enemyChoice = *chosen;
	std::uint8_t enemySlot = *chosen;
	if (input.enemySlot) {
		if (*input.enemySlot > 3 || !usable(state.battlers[1], *input.enemySlot)) {
			return fail(std::format("battle: the enemy has no move with PP in slot {}", *input.enemySlot));
		}
		enemySlot = *input.enemySlot;
	}
	if (input.run) {
		return run(state, enemySlot, data, std::move(turn));
	}
	if (input.heal) {
		return healed(state, *input.heal, enemySlot, data, std::move(turn));
	}
	if (input.ball) {
		return thrown(state, *input.ball, value, enemySlot, data, std::move(turn));
	}
	if (input.switchTo) {
		return switched(state, *input.switchTo, enemySlot, data, std::move(turn));
	}
	std::array<std::uint8_t, 2> slot{bideSlot(state.battlers[0], data).value_or(input.playerSlot), enemySlot};
	std::array<int, 2> priority{};
	for (std::size_t who = 0; who < 2; ++who) {
		auto m = moveOf(data, state.battlers[who].moves[slot[who]]);
		if (!m) {
			return std::unexpected(m.error());
		}
		priority[who] = (*m)->priority;
	}
	// Equal speeds draw at every sort of the battlers by speed (battle.md, Turn order).
	// The order compares speeds with their stages (battle.md, Turn order).
	const std::uint32_t speed0 = orderSpeed(state.battlers[0]);
	const std::uint32_t speed1 = orderSpeed(state.battlers[1]);
	const bool tie = speed0 == speed1;
	std::uint8_t first = 0;
	if (priority[0] != priority[1]) {
		// No tie draw in this sort; the later sorts by speed still draw (battle.md, Turn order).
		first = priority[0] > priority[1] ? 0 : 1;
	} else if (!tie) {
		first = speed0 > speed1 ? 0 : 1;
	} else {
		first = state.rng.next() % 2 == 0 ? 0 : 1;  // even, the player first
	}
	for (int i = 0; i < 4; ++i) {
		state.rng.next();  // the turn's opening draws; what they decide is not known
	}
	for (std::uint8_t who : {first, static_cast<std::uint8_t>(1 - first)}) {
		if (tie) {
			state.rng.next();  // the sort before each action
		}
		auto r = play(state, who, slot[who], data, turn);
		if (!r) {
			return std::unexpected(r.error());
		}
		if (who == 0 && !turn.actions.empty() && turn.actions.back().battler == 0) {
			state.lastMove = turn.actions.back().move;  // missed or not
			state.lastMoveUnknown = false;
		}
		if (state.over) {
			if (who == first) {
				state.rng.next();  // the fainted side's action, not made
			}
			state.rng.next();  // the turn's end, one draw
			state.turns += 1;
			return turn;
		}
	}
	// Poison and burn, then a trap, at the turn's end, battler by battler in the turn's order, with no draw (battle.md,
	// Burn and poison; Wrap and Bind).
	for (std::uint8_t who : {first, static_cast<std::uint8_t>(1 - first)}) {
		Battler &b = state.battlers[who];
		const std::uint16_t lost = residual(b);
		if (lost >= b.hp && lost > 0) {
			return fail("battle: a faint from poison or a burn is not measured");
		}
		b.hp = static_cast<std::uint16_t>(b.hp - lost);
		turn.residual[who] = lost;
		auto squeezed = squeeze(b);
		if (!squeezed) {
			return std::unexpected(squeezed.error());
		}
		if (*squeezed >= b.hp && *squeezed > 0) {
			return fail("battle: a faint from a effect::trap is not measured");
		}
		b.hp = static_cast<std::uint16_t>(b.hp - *squeezed);
		turn.squeezed[who] = *squeezed;
	}
	for (std::uint8_t &left : state.chant) {
		if (left != 0) {
			--left;  // battle.md, Lucky Chant
		}
	}
	for (std::uint8_t &left : state.locked) {
		if (left != 0) {
			--left;  // battle.md, Lock-On
		}
	}
	if (tie) {
		state.rng.next();  // two sorts at the turn's end, before its closing pair, and one after
		state.rng.next();
	}
	state.rng.next();  // the turn's closing pair
	state.rng.next();
	if (tie) {
		state.rng.next();
	}
	state.turns += 1;
	return turn;
}

BattleState begin(Kind kind, const Battler &player, const Battler &enemy, std::uint32_t seed, bool criticals) {
	BattleState s{.kind = kind, .battlers = {player, enemy}, .rng = {seed}, .criticals = criticals};
	const int sorts = player.speed == enemy.speed ? 1 : 0;  // a speed sort before the ability pass and after it
	for (int i = 0; i < 4 + sorts + 2 + sorts; ++i) {  // four as the battle opens, the pass's two
		s.rng.next();
	}
	return s;
}

}  // namespace pt::sim::battle
