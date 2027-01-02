// Turns: the actions that are not moves: running, balls, items, switching and sending in, and the Great
// Marsh's turn (battle.md, Running; Catching; Switching; The Great Marsh's battle).

#include "sim/battle/turn_internal.h"

#include <algorithm>
#include <array>
#include <format>
#include <ranges>
#include <utility>

#include "sim/battle/balls.h"
#include "sim/battle/effects_internal.h"

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

// A Smoke Ball gets its holder out of a battle with a wild Pokémon, from what holds it too (battle-moves.md, Held items).
bool slips(const Battler &b, const Data &data) {
	return heldBy(b, data.holds).effect == HoldEffect::SmokeBall;
}

}  // namespace

// Whether battler 0 gets away from battler 1: with no draw by its ability or its speed, else by one (battle.md, Running).
// Of two wild Pokémon only battler 1's speed counts (battle-doubles.md, Two wild Pokémon beside a companion).
bool getsAway(BattleState &state, const Data &data) {
	const Battler &self = state.battlers[0], &foe = state.battlers[1];
	if (self.ability == Ability::RunAway || slips(self, data) || self.speed >= foe.speed) {
		return true;
	}
	const std::uint32_t odds = (self.speed * 128u / foe.speed + 30u * state.escapes) & 0xFF;
	state.escapes += 1;
	return state.rng.next() % 256 < odds;
}

// The player's run, after the enemy's choice (battle.md, Running).
Result<Turn> run(BattleState &state, std::uint8_t enemySlot, const Data &data, Turn turn) {
	if (!slips(state.battlers[0], data) && runBarred(state)) {
		// it cannot escape and is asked again: no turn, the enemy's choice drawn (battle-moves.md, Mean Look)
		return turn;
	}
	BattleState next = state;
	openAction(next, data.holds);
	if (getsAway(next, data)) {
		next.over = next.ran = turn.ran = true;
		state = std::move(next);
		return turn;
	}
	next.rng.next();  // a pair after the failed run
	next.rng.next();
	if (auto r = alone(next, 1, enemySlot, data, turn); !r) {
		return std::unexpected(r.error());
	}
	state = std::move(next);
	return turn;
}

// A roamer's choice (battle.md, A roamer's flight): it flees unless something holds it, and else takes any move it can.
// Fleeing it keeps slot 0, whose move gives its place in the turn.
Result<std::uint8_t> chooseRoamer(BattleState &state, const Data &data) {
	constexpr int kScoreDraws = 4;  // one a move slot, thrown away
	const Battler &self = state.battlers[1];
	state.fleeing = false;
	if (std::ranges::none_of(std::views::iota(std::uint8_t{0}, std::uint8_t{4}),
							 [&](std::uint8_t slot) { return usable(self, slot); })) {
		return chooseEnemy(state, data);  // it struggles
	}
	for (int i = 0; i < kScoreDraws; ++i) {
		state.rng.next();
	}
	const std::uint8_t trapper = state.battlers[0].ability;
	const bool held = (self.condition & (kHeld | kTrapTurns)) != 0 || trapper == Ability::ShadowTag ||
					  (trapper == Ability::ArenaTrap && self.ability != Ability::Levitate);
	if (held) {
		return chooseEnemy(state, data);
	}
	state.fleeing = true;
	return std::uint8_t{0};
}

// Whether battler `who`'s action is a roamer's flight, and not a move.
bool flees(const BattleState &state, std::uint8_t who) {
	return who == 1 && state.roamer && state.fleeing;
}

// The flight at its place in the turn: the battle ends, but not if a move holds the roamer by now; then one pair is
// drawn, and the turn goes on. It draws nothing itself.
bool leaves(BattleState &state) {
	state.fleeing = false;
	if ((state.battlers[1].condition & (kHeld | kTrapTurns)) != 0) {
		pass(state);
		return false;
	}
	state.over = state.ran = true;
	state.turns += 1;
	return true;
}

// After an action that is not a move (a failed ball, an item): one pair, the enemy's move, the closing pair, as after a
// failed run.
Result<Turn> enemyAlone(BattleState &state, BattleState next, std::uint8_t enemySlot, const Data &data, Turn turn) {
	next.rng.next();
	next.rng.next();
	if (auto r = alone(next, 1, enemySlot, data, turn); !r) {
		return std::unexpected(r.error());
	}
	state = std::move(next);
	return turn;
}

// A ball's catch value, or why it cannot be thrown; checked before the enemy's choice draws.
Result<std::uint32_t> throwable(const BattleState &state, std::uint16_t ball, const ThrowAt &at, const Data &data) {
	const Battler &foe = state.battlers[at.foe & 3];
	if (foe.species >= data.species.size()) {
		return fail(std::format("battle: no species {}", foe.species));
	}
	const auto tenths = ballTenths(state, ball, at);
	return tenths ? catchValue(foe, *tenths, data.species[foe.species].catchRate, foe.status) : tenths;
}

// A thrown ball's shakes: a draw each until one fails or four pass (battle.md, Catching).
Turn::Throw shaken(BattleState &state, const BallThrown &ball) {
	const bool master = ball.item == kMasterBall;
	Turn::Throw t{.ball = ball.item};
	if (!master && ball.value >= 255) {
		t.shakes = 4;
	} else {
		const std::uint16_t below = master ? 0x4103 : shakeThreshold(ball.value);
		while (t.shakes < 4 && state.rng.next() < below) {
			++t.shakes;
		}
	}
	t.caught = master || t.shakes == 4;
	return t;
}

// The player's ball, after the enemy's choice (battle.md, Catching): the turn's opening draws, a draw a shake until
// one fails or four pass, then as a failed run.
Result<Turn> thrown(BattleState &state, std::uint16_t ball, std::uint32_t value, std::uint8_t enemySlot,
                    const Data &data, Turn turn) {
	BattleState next = state;
	openAction(next, data.holds);
	turn.thrown = shaken(next, {.item = ball, .value = value});
	if (turn.thrown->caught) {
		next.over = next.caught = true;
		next.turns += 1;
		state = std::move(next);
		return turn;
	}
	return enemyAlone(state, std::move(next), enemySlot, data, std::move(turn));
}

// What the player's item does to battler 0, before any draw (battle.md, Healing items).
Result<void> heals(BattleState &state, const TurnInput &input, const Data &data, Turn &turn) {
	if ((state.battlers[0].moveEffects & kEmbargoed) != 0) {
		return fail("battle: a bag item on a battler under Embargo is not measured");
	}
	const Battler before = state.battlers[0];
	const std::uint8_t mist = state.mist[0];
	Battler &self = state.battlers[0];
	if (input.treated) {
		self = input.treated->battler;
		state.mist[0] = input.treated->mist;
	}
	const std::uint16_t given = std::min<std::uint16_t>(*input.heal, static_cast<std::uint16_t>(self.maxHp - self.hp));
	self.hp = static_cast<std::uint16_t>(self.hp + given);
	turn.healed = given;
	if (input.treated && input.treated->item != 0) {
		turn.aids.push_back(aidOf(0, before, self, input.treated->item, data));
		turn.aids.back().guards = state.mist[0] > mist;
	}
	return {};
}

// The player's item (battle.md, Healing items): done as it is chosen, then the turn's opening draws and the
// enemy's move alone.
Result<Turn> healed(BattleState &state, const TurnInput &input, std::uint8_t enemySlot, const Data &data, Turn turn) {
	BattleState next = state;
	if (auto r = heals(next, input, data, turn); !r) {
		return std::unexpected(r.error());
	}
	openAction(next, data.holds);
	return enemyAlone(state, std::move(next), enemySlot, data, std::move(turn));
}

// The trainer's bag item in place of its move (battle.md, The trainer's items): its use, then the player's move
// alone.
Result<Turn> trainerUsed(BattleState &state, std::uint16_t item, std::uint8_t playerSlot, const Data &data,
                         Turn turn) {
	if ((state.battlers[1].moveEffects & kEmbargoed) != 0) {
		if (auto r = unmeasured(data, "battle: a trainer's item on a battler under Embargo is not measured"); !r) {
			return std::unexpected(r.error());
		}
	}
	BattleState next = state;
	if (auto r = useItem(next.battlers[1], item, data); !r && !past(data, r.error())) {
		return std::unexpected(r.error());
	}
	turn.trainerItem[1] = item;
	turn.aids.push_back(aidOf(1, state.battlers[1], next.battlers[1], item, data));
	openAction(next, data.holds);
	next.rng.next();
	next.rng.next();
	if (auto r = alone(next, 0, playerSlot, data, turn); !r) {
		return std::unexpected(r.error());
	}
	state = std::move(next);
	return turn;
}

// A turn in which neither side uses a move (battle.md, Both sides' actions): the player's switch or item, and the
// trainer's switch or bag item, in a double battle's order.
Result<Turn> bothAct(BattleState &state, const TurnInput &input, std::optional<std::size_t> enemySwitch,
                     std::optional<std::uint16_t> enemyItem, const Data &data, Turn turn) {
	BattleState next = state;
	PlayerActs instead;
	if (input.switchTo) {
		instead.swaps[0] = input.switchTo;
	} else if (auto r = heals(next, input, data, turn); r) {
		instead.uses[0] = true;
	} else {
		return std::unexpected(r.error());
	}
	TrainerSwaps trainerSwaps{};
	trainerSwaps[1] = enemySwitch;
	if (enemySwitch) {
		turn.enemySwitched = next.reserveMember[*enemySwitch];
	}
	turn.trainerItem[1] = enemyItem.value_or(0);
	if (auto r = fight(next, {}, data, turn, instead, trainerSwaps); !r) {
		return std::unexpected(r.error());
	}
	next.lastMove = 0;
	next.lastMoveUnknown = false;
	state = std::move(next);
	return turn;
}

// The targets of a move that plays with nobody on the other side.
constexpr std::array kUntargeted{Target::User, Target::UserSide, Target::Field};

// The rest of a turn whose newcomer on `side` fell to the rocks (battle-moves-3.md, Onto what lies on a side): a foe's
// gives its experience at once, the other side's move in `slot` finds no target, and the turn closes as at any faint. No
// slot: the other side has acted.
Result<void> fellComingIn(BattleState &state, std::uint8_t side, std::optional<std::uint8_t> slot, const Data &data, Turn &turn) {
	state.over = true;
	if (auto r = knockedOut(state, side, data, turn); !r) {
		return r;
	}
	passFallen(state);
	if (side == 1) {
		if (auto r = giveGains(state, turn); !r) {
			return r;
		}
	}
	if (slot) {
		const auto other = static_cast<std::uint8_t>(1 - side);
		const Choice choice{.slot = *slot, .target = side};
		const std::uint16_t move = moveIn(state.battlers[other], *slot);
		if (move < data.moves.size() && std::ranges::contains(kUntargeted, data.moves[move].target, raw<Target>)) {
			if (auto r = acts(state, other, choice, data, {0, 1, 2, 3}, turn); !r) {
				return r;
			}
			passFallen(state);  // the move's own pass, which draws for the one that stands
		} else {
			moveAtNothing(state, other, choice, turn);
		}
	}
	return closeFallen(state, data, turn);
}

// The player's switch, after the enemy's choice (battle.md, Switching): the newcomer in, one pair, the enemy's move.
Result<Turn> switched(BattleState &state, const Battler &newcomer, std::uint8_t enemySlot, const Data &data, Turn turn) {
	state.lastMove = 0;  // the foe's own action comes after it, and ends what its switch-out test would read
	state.lastMoveUnknown = false;
	BattleState next = state;
	openAction(next, data.holds);
	bool pursued = !flees(next, 1) && enemySlot < next.battlers[1].moves.size() &&
				   next.battlers[1].moves[enemySlot] < data.moves.size() &&
				   data.moves[next.battlers[1].moves[enemySlot]].effect == Effect::Pursuit;
	if (pursued) {
		const BattleState before = next;
		const Turn turnBefore = turn;
		if (auto r = pursue(next, 1, enemySlot, 0, data, turn); !r) {
			if (!past(data, r.error())) {
				return std::unexpected(r.error());
			}
			next = before;  // a move like any other, at the newcomer
			turn = turnBefore;
			pursued = false;
		}
	}
	next.battlers[0] = newcomer;
	next.battlers[0].stages.fill(kNeutralStage);
	unlock(next, 0);
	forgetEffects(next.battlers[0]);
	let(next, 0);
	next.cameInTurn[0] = true;
	arrive(next, 0, data);
	next.trapper[0] = kNoBattler;
	if (auto r = landOn(next, 0, data, true); !r) {
		return std::unexpected(r.error());
	}
	if (!standing(next, 0)) {
		if (auto r = fellComingIn(next, 0, pursued ? std::nullopt : std::optional{enemySlot}, data, turn); !r) {
			return std::unexpected(r.error());
		}
		state = std::move(next);
		return turn;
	}
	arrivalPass(next, data);
	if (pursued) {
		if (auto r = closeTurn(next, data, turn); !r) {
			return std::unexpected(r.error());
		}
	} else if (auto r = alone(next, 1, enemySlot, data, turn); !r) {
		return std::unexpected(r.error());
	}
	state = std::move(next);
	return turn;
}

// The player's move after the reserve `index` comes in, as the player's own switch the other way round (battle.md,
// The trainer's switch out): the turn's opening draws, the newcomer's ability pass, the player's move, the closing pair.
Result<Turn> enemySwitched(BattleState &state, std::size_t index, std::uint8_t playerSlot, const Data &data, Turn turn) {
	BattleState next = state;
	openAction(next, data.holds);
	const std::uint8_t member = next.reserveMember[index];
	swapIn(next, 1, index, data);
	turn.enemySwitched = member;
	if (auto r = landOn(next, 1, data, true); !r) {
		return std::unexpected(r.error());
	}
	if (standing(next, 1)) {
		arrivalPass(next, data);
	}
	if (auto r = standing(next, 1) ? alone(next, 0, playerSlot, data, turn) : fellComingIn(next, 1, playerSlot, data, turn); !r) {
		return std::unexpected(r.error());
	}
	state = std::move(next);
	return turn;
}

// `newcomer` out on `side`: stages neutral, and nothing of the one before it kept.
void enter(BattleState &state, const Battler &newcomer, std::uint8_t side, const Data &data) {
	// One that fell lends its moves to Assist yet (battle-moves-2.md, Assist). What Mimic replaced is not kept, and neither
	// is the place of each of two battlers that share a party.
	const Battler &gone = state.battlers[side];
	const std::uint8_t place = benchOf(state, side).out;
	if (gone.hp == 0 && (gone.counters & kMimicked) == 0 && !sharesParty(state, side) && place < kPartyPlaces) {
		state.fallen[side][place] = gone.moves;
	}
	state.battlers[side] = newcomer;
	state.battlers[side].stages.fill(kNeutralStage);
	unlock(state, side);
	forgetEffects(state.battlers[side]);
	let(state, side);
	arrive(state, side, data);
	state.trapper[side] = kNoBattler;
	state.aimedLast[side] = 0;
	if (side == 1) {
		state.lastMove = 0;
		state.lastMoveUnknown = false;
	}
}

// `member` in a double battle's place `battler`, as its party entry makes it, with nothing kept of the one before it.
void comeIn(BattleState &state, std::uint8_t battler, const Battler &member, const Data &data) {
	state.battlers[battler] = member;
	let(state, battler);
	arrive(state, battler, data);
	state.trapper[battler] = kNoBattler;
	unlock(state, battler);
}

const Battler *swapOf(const std::array<std::optional<Battler>, 2> &swaps, std::uint8_t battler) {
	const auto &swap = swaps[battler / 2u & 1u];
	return battler % kSides == 0 && swap ? &*swap : nullptr;
}

bool actsForMove(const PlayerActs &instead, std::uint8_t battler) {
	const std::size_t place = battler / 2u;
	return battler % 2 == 0 && (instead.swaps[place] || instead.uses[place] || (battler == 0 && (instead.run || instead.ball)));
}

Result<void> landOn(BattleState &state, std::uint8_t battler, const Data &data, bool mayFall) {
	Battler &b = state.battlers[battler];
	if (auto r = spikesIn(state, battler); !r && !past(data, r.error())) {
		return r;
	}
	auto pricked = prickedIn(state, battler);  // battle-moves-4.md, Spikes
	if (pricked && *pricked != 0 && *pricked == b.hp && !mayFall) {
		pricked = fail(std::format("battle: battler {} fainting to Spikes is not measured", battler));
	}
	if (!pricked && !past(data, pricked.error())) {
		return std::unexpected(pricked.error());
	}
	b.hp = static_cast<std::uint16_t>(b.hp - pricked.value_or(0));
	state.arrivals[battler].pricked = pricked.value_or(0);
	auto rocked = rocksIn(state, battler, data);  // battle-moves-3.md, Stealth Rock
	if (rocked && *rocked != 0 && *rocked == state.battlers[battler].hp && !mayFall) {
		rocked = fail(std::format("battle: battler {} fainting to Stealth Rock is not measured", battler));
	}
	if (!rocked && !past(data, rocked.error())) {
		return std::unexpected(rocked.error());
	}
	b.hp = static_cast<std::uint16_t>(b.hp - rocked.value_or(0));
	state.arrivals[battler].rocks = rocked.value_or(0);
	return {};
}

Result<void> pursueLeaver(BattleState &state, std::uint8_t leaver, const std::array<Choice, 4> &choice, const Data &data, Turn &turn,
                          std::array<bool, 4> &pursued) {
	for (std::uint8_t foe = (leaver + 1u) % kSides; foe < state.count; foe = static_cast<std::uint8_t>(foe + kSides)) {
		const std::uint16_t move = turn.pending[foe];
		if (move == 0 || move >= data.moves.size() || data.moves[move].effect != Effect::Pursuit || !standing(state, foe) ||
		    !standing(state, leaver)) {
			continue;
		}
		const BattleState before = state;
		const Turn turnBefore = turn;
		if (auto r = pursue(state, foe, choice[foe].slot, leaver, data, turn); r) {
			pursued[foe] = true;
			turn.pending[foe] = 0;
		} else if (past(data, r.error())) {
			state = before;  // a move like any other, at its place
			turn = turnBefore;
		} else {
			return r;
		}
	}
	return {};
}

Result<bool> playInstead(BattleState &state, std::uint8_t who, const PlayerActs &instead, const Data &data, Turn &turn) {
	const std::size_t place = who / 2u;
	if (instead.swaps[place]) {
		comeIn(state, who, *instead.swaps[place], data);
		if (auto r = landOn(state, who, data); !r) {
			return std::unexpected(r.error());
		}
		turn.switchOrder.push_back(who);
		state.cameInTurn[who] = true;
		arrivalPass(state, data);  // a move's, and nothing else is drawn (battle-doubles.md, A switch by choice)
		return true;
	}
	if (who == 0 && instead.run) {
		if (getsAway(state, data)) {
			state.over = state.ran = turn.ran = true;
			return false;
		}
	} else {
		itemPick(state);
		if (who == 0 && instead.ball) {
			turn.thrown = shaken(state, *instead.ball);
			if (turn.thrown->caught) {
				state.over = state.caught = true;
				return false;
			}
		}
	}
	pass(state);
	return true;
}

// The bag's items in a double battle (battle-doubles.md, Items from the bag): the ball's throw, if there is one.
Result<std::optional<BallThrown>> admittedItems(const BattleState &state, const TurnInput &input, const Data &data) {
	for (std::size_t place = 0; place < input.uses.size(); ++place) {
		const auto b = static_cast<std::uint8_t>(2 * place);
		if (input.uses[place] && (!standing(state, b) || (state.multi && b == 2) || input.swaps[place] || input.run)) {
			return fail(std::format("battle: an item is not battler {}'s action", b));
		}
		if (input.treatedAt[place] && (state.battlers[b].moveEffects & kEmbargoed) != 0) {
			return fail("battle: a bag item on a battler under Embargo is not measured");
		}
	}
	if (!input.ball) {
		return std::nullopt;
	}
	const std::uint8_t foe = input.throwAt.foe;
	if (state.kind != Kind::Wild || input.run || input.uses[0] || input.swaps[0] || !standing(state, 0)) {
		return fail("battle: a ball is thrown only alone, in a wild battle");
	}
	if ((foe != 1 && foe != 3) || !standing(state, foe) || standing(state, foe ^ 2)) {
		return fail("battle: a ball is aimed at the last wild Pokémon standing");
	}
	if (hiddenAway(state.battlers[foe], data)) {
		return fail("battle: a ball cannot be aimed at a hidden Pokémon");
	}
	auto value = throwable(state, *input.ball, input.throwAt, data);
	if (!value) {
		return std::unexpected(value.error());
	}
	return BallThrown{.item = *input.ball, .value = *value};
}

namespace {

// The foe that stands whose ability keeps battler `b` from running or leaving: Shadow Tag, but not from one with Shadow Tag;
// Arena Trap, one that touches the ground; Magnet Pull, a Steel type (battle.md, Kept in).
std::optional<std::uint8_t> trapperOf(const BattleState &state, std::uint8_t b) {
	const Battler &self = state.battlers[b];
	const auto is = [&](Type type) { return std::ranges::contains(self.types, raw(type)); };
	const bool shadow = self.ability == Ability::ShadowTag, steel = is(Type::Steel);
	const bool lifted = self.ability == Ability::Levitate || (self.moveEffects & kMagnetRisen) != 0 || is(Type::Flying);
	const bool grounded = state.gravity > 0 || !lifted;
	for (std::uint8_t foe = (b + 1u) % kSides; foe < state.count; foe = static_cast<std::uint8_t>(foe + kSides)) {
		const auto by = static_cast<Ability>(state.battlers[foe].ability);
		if (standing(state, foe) && ((by == Ability::ShadowTag && !shadow) || (by == Ability::ArenaTrap && grounded) ||
									 (by == Ability::MagnetPull && steel))) {
			return foe;
		}
	}
	return std::nullopt;
}

bool heldFast(const Battler &self) {
	return (self.moveEffects & kRooted) != 0 || (self.condition & (kHeld | kTrapTurns)) != 0;
}

}  // namespace

bool staysIn(const BattleState &state, std::uint8_t b, const Data &data) {
	return heldBy(state.battlers[b], data.holds).effect != HoldEffect::ShedShell && mustStay(state, b);
}

bool mustStay(const BattleState &state, std::uint8_t b) {
	return heldFast(state.battlers[b]) || trapperOf(state, b);
}

std::optional<Barred> runBarred(const BattleState &state) {
	const Battler &self = state.battlers[0];
	if (self.ability == Ability::RunAway) {
		return std::nullopt;
	}
	const auto by = trapperOf(state, 0);
	return by || heldFast(self) ? std::optional<Barred>{Barred{by}} : std::nullopt;
}

// A run in a double battle (battle-doubles.md, Two wild Pokémon beside a companion).
Result<void> admittedRun(const BattleState &state, const Data &data) {
	if (state.kind != Kind::Wild || !standing(state, 0)) {
		return fail("battle: running is from wild Pokémon, by a battler that stands");
	}
	return !slips(state.battlers[0], data) && runBarred(state) ? fail("battle: running while rooted, held, bound or beside a trapping ability") : Result<void>{};
}

// Whether the double battle's player battlers that `input` switches can leave (battle-doubles.md, A switch by choice).
Result<void> admittedSwaps(const BattleState &state, const TurnInput &input, const Data &data) {
	for (const std::uint8_t b : {std::uint8_t{0}, std::uint8_t{2}}) {
		const Battler *in = swapOf(input.swaps, b);
		if (in == nullptr) {
			continue;
		}
		const Battler &out = state.battlers[b];
		if (!standing(state, b) || in->hp == 0 || (state.multi && b != 0)) {
			return fail("battle: a switch is from one of the player's that stands to one able to fight");
		}
		if (lockedSlot(out, data)) {
			return fail("battle: a switch while a move holds the player's battler");
		}
		if (staysIn(state, b, data)) {
			return fail("battle: this battler can't be switched out");
		}
	}
	return {};
}

Result<void> replace(BattleState &state, std::uint8_t battler, const Battler &member, const Data &data) {
	if (state.count != 4 || state.replacing != battler || battler >= state.count) {
		return fail(std::format("battle: battler {} does not wait for a member", battler));
	}
	if (member.hp == 0) {
		return fail("battle: the member sent in has fainted");
	}
	comeIn(state, battler, member, data);
	state.playerReserves -= 1;
	state.replacing = kNoBattler;
	if (state.toxicSpikes[battler % kSides] != 0) {
		if (auto r = unmeasured(data,
		                         "battle: a member sent in onto Toxic Spikes in a double battle is not measured"); !r) {
			return r;
		}
	}
	if (auto r = landOn(state, battler, data); !r) {
		return r;
	}
	// Both down: the second is asked for once the first is in (battle-doubles.md, Both down).
	const auto other = static_cast<std::uint8_t>(battler ^ 2);
	if (!state.multi && !standing(state, other) && state.playerReserves > 0) {
		state.replacing = other;
		return {};
	}
	(void)sortBySpeed(state, data.holds);  // the turn's second closing sort, with the newcomer
	arrivalPass(state, data);  // the turn's closing pass
	(void)sortBySpeed(state, data.holds);
	return {};
}

Result<void> sendIn(BattleState &state, const Battler &newcomer, const Data &data, std::uint8_t side) {
	if (side > 1 || (side == 1 && state.kind != Kind::Trainer) || !state.over || state.ran ||
	    state.battlers[side].hp != 0 || newcomer.hp == 0 || (state.battlers[1 - side].hp == 0 && side != 1)) {
		return fail("battle: a Pokémon is sent in only after its side's fainted, to one able to fight");
	}
	enter(state, newcomer, side, data);
	if (auto r = landOn(state, side, data, true); !r) {
		return r;
	}
	// Both down: the player's comes in next. One that falls to the rocks draws nothing, and its side sends in again.
	state.over = !standing(state, 0) || !standing(state, 1);
	if (!state.over) {  // the ability pass, one for both newcomers (battle.md, The turn's end after a knock-out)
		arrivalPass(state, data);
	}
	return {};
}

Result<void> shiftIn(BattleState &state, const Battler &newcomer, const Data &data) {
	if (state.kind != Kind::Trainer || state.over || newcomer.hp == 0) {
		return fail("battle: a free switch is made only in a trainer battle that goes on, to one able to fight");
	}
	enter(state, newcomer, 0, data);
	return landOn(state, 0, data);
}

Result<std::uint8_t> sendInNext(BattleState &state, const Data &data) {
	if (state.reserves == 0) {
		return fail("battle: the trainer has no Pokémon left to send in");
	}
	auto picked = state.reserves == 1 ? Result<std::size_t>{0} :
	              nextMember(std::span<const Battler>(state.reserve.data(), state.reserves), state.battlers[1],
	                         state.battlers[0], data);
	if (!picked && !past(data, picked.error())) {
		return std::unexpected(picked.error());
	}
	const std::size_t at = picked.value_or(0);
	const std::uint8_t member = state.reserveMember[at];
	BattleState next = state;
	if (auto r = sendIn(next, state.reserve[at], data, 1); !r) {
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

// The Great Marsh's share of a rate by its catch or flee byte: 10/40 at 0, 10/10 at 6, 40/10 at 12
// (battle.md, The Great Marsh's battle).
constexpr std::array<std::pair<std::uint8_t, std::uint8_t>, kMarshMost + 1> kMarshShares{{
	{10, 40}, {10, 35}, {10, 30}, {10, 25}, {10, 20}, {10, 15}, {10, 10},
	{15, 10}, {20, 10}, {25, 10}, {30, 10}, {35, 10}, {40, 10},
}};
std::uint32_t marshShare(std::uint32_t rate, std::uint8_t byte) {
	return rate * kMarshShares[byte].first / kMarshShares[byte].second;
}

// Bait and mud: one byte moves by `always`, the other by `chance` unless the draw % 10 is 0.
struct Thrown {
	MarshAction action;
	std::uint8_t BattleState::*always;
	int alwaysStep;
	std::uint8_t BattleState::*chance;
	int chanceStep;
};
constexpr std::array<Thrown, 2> kThrown{{
	{MarshAction::Bait, &BattleState::marshCatch, 1, &BattleState::marshFlee, 1},
	{MarshAction::Mud, &BattleState::marshFlee, -1, &BattleState::marshCatch, -1},
}};
constexpr std::uint32_t kPicks = 10, kFleeRoll = 255;

void moveByte(BattleState &s, std::uint8_t BattleState::*byte, int step) {
	s.*byte = static_cast<std::uint8_t>(std::clamp(int(s.*byte) + step, 0, int(kMarshMost)));
}

Result<void> marshFleeTest(BattleState &state, const Data &data) {
	const Battler &foe = state.battlers[1];
	if (foe.species >= data.species.size()) {
		return fail(std::format("battle: no species {}", foe.species));
	}
	const std::uint32_t flee = marshShare(data.species[foe.species].safariFlee, state.marshFlee);
	state.fleeing = state.rng.next() % kFleeRoll <= flee;
	return {};
}

// A turn of the Great Marsh's battle (battle.md, The Great Marsh's battle): the turn's opening draws; a run,
// which always gets away; else the player's ball, bait or mud, the wild Pokémon's flee if it chose one, and
// the next menu's draws.
Result<Turn> stepMarsh(BattleState &state, const TurnInput &input, const Data &data) {
	if (!input.marsh || input.run || input.ball || input.switchTo || input.heal || input.enemySlot) {
		return fail("battle: the Great Marsh's battle takes only a ball, bait, mud or a run");
	}
	const Battler &foe = state.battlers[1];
	if (foe.species >= data.species.size()) {
		return fail(std::format("battle: no species {}", foe.species));
	}
	Turn turn;
	Turn::Marsh m;
	BattleState next = state;
	next.turns += 1;
	opening(next);
	// At equal speeds the game sorts after the opening, after the action and around the closing pair; a sort
	// draws only then (battle.md, The Great Marsh's battle).
	(void)sortBySpeed(next, data.holds);
	if (*input.marsh == MarshAction::Run) {
		next.over = next.ran = true;
		m.balls = next.balls;
		turn.marsh = m;
		state = std::move(next);
		return turn;
	}
	if (*input.marsh == MarshAction::Ball) {
		if (next.balls == 0) {
			return fail("battle: no ball is left to throw");
		}
		--next.balls;
		const auto tenths = ballTenths(next, kSafariBall, {});
		if (!tenths) {
			return std::unexpected(tenths.error());
		}
		const auto value =
			catchValue(foe, *tenths, marshShare(data.species[foe.species].catchRate, next.marshCatch), 0);
		if (!value) {
			return std::unexpected(value.error());
		}
		Turn::Throw t{.ball = kSafariBall};
		const std::uint16_t below = shakeThreshold(*value);
		while (t.shakes < 4 && (*value >= 255 || next.rng.next() < below)) {
			++t.shakes;
		}
		t.caught = t.shakes == 4;
		turn.thrown = t;
		next.over = next.caught = t.caught;
		m.ballsOut = !t.caught && next.balls == 0;
		next.over = next.over || m.ballsOut;
	} else {
		const auto *thrown = std::ranges::find(kThrown, *input.marsh, &Thrown::action);
		m.threw = *input.marsh;
		m.pick = static_cast<std::uint8_t>(next.rng.next() % kPicks);
		moveByte(next, thrown->always, thrown->alwaysStep);
		if (m.pick != 0) {
			moveByte(next, thrown->chance, thrown->chanceStep);
		}
	}
	(void)sortBySpeed(next, data.holds);
	if (!next.over && next.fleeing) {
		m.fled = next.over = true;
	}
	if (!next.over) {
		(void)sortBySpeed(next, data.holds);
		(void)sortBySpeed(next, data.holds);
		next.rng.next();  // the closing pair, as a battle's start makes (battle.md, The Great Marsh's battle)
		next.rng.next();
		(void)sortBySpeed(next, data.holds);
		if (auto r = marshFleeTest(next, data); !r) {
			return std::unexpected(r.error());
		}
	}
	m.balls = next.balls;
	turn.marsh = m;
	state = std::move(next);
	return turn;
}

void seed(BattleState &state, std::uint32_t from) {
	state.rng = Lcg{from};
	opening(state);
}

void openBattle(BattleState &state, const Data &data) {
	(void)sortBySpeed(state, data.holds);
	(void)tracePass(state);
	for (const std::uint8_t b : state.speedOrder) {
		if (b < state.count) {
			arrive(state, b, data);
		}
	}
	(void)sortBySpeed(state, data.holds);
}

}  // namespace pt::sim::battle
