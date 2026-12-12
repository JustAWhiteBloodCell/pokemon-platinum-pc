#include "sim/battle/turn.h"

#include <algorithm>
#include <format>
#include <utility>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

using formats::move::Move;

// The battlers in their own order: a single battle's speed order where no sort draws.
constexpr std::array<std::uint8_t, 4> kInOrder{0, 1, 2, 3};
// The draws as a turn opens, after the choices (battle.md, Turn order).
constexpr int kOpeningDraws = 4;

void opening(BattleState &state) {
	for (int i = 0; i < kOpeningDraws; ++i) {
		state.rng.next();
	}
}

// The held items' check after a move (battle-moves.md, Held items): the user's, then each battler the move
// reached, in the order it reached them.
void afterMove(BattleState &state, std::uint8_t who, std::size_t from, const Data &data, Turn &turn) {
	std::array<bool, 4> checked{};
	const auto check = [&](std::uint8_t b) {
		if (b < state.count && !checked[b]) {
			checked[b] = true;
			turn.berried[b] = static_cast<std::uint16_t>(turn.berried[b] + heldHeal(state, b, data));
		}
	};
	check(who);
	for (std::size_t i = from; i < turn.actions.size(); ++i) {
		check(turn.actions[i].target);
	}
}

// A single battle ends when a battler faints: one draw, in place of the passes a standing pair would draw (battle.md,
// Fainting).
bool faintEnds(BattleState &state) {
	if (state.count != 2 || (standing(state, 0) && standing(state, 1))) {
		return false;
	}
	state.rng.next();
	state.over = true;
	return true;
}

// After the first mover knocks itself out in its confusion, the other's move goes at no target: its PP spent,
// with no draw (battle.md, Confusion).
void moveAtNothing(BattleState &state, std::uint8_t who, const Choice &choice, Turn &turn) {
	Battler &self = state.battlers[who];
	if (choice.slot < self.pp.size() && self.pp[choice.slot] > 0) {
		self.pp[choice.slot] -= 1;
	}
	turn.actions.push_back({.battler = who, .slot = choice.slot, .move = moveIn(self, choice.slot)});
}

// A single battle's one move of the turn, after an action that is not a move: the move, then the turn's closing pair,
// one draw after a faint.
Result<void> alone(BattleState &state, std::uint8_t who, std::uint8_t slot, const Data &data, Turn &turn) {
	const std::size_t from = turn.actions.size();
	if (auto r = act(state, who, {.slot = slot, .target = static_cast<std::uint8_t>(1 - who)}, data, kInOrder, turn); !r) {
		return r;
	}
	afterMove(state, who, from, data, turn);
	faintEnds(state);
	state.rng.next();
	if (!state.over) {
		state.rng.next();
	}
	state.turns += 1;
	return {};
}

}  // namespace

namespace {

// The abilities that keep a foe from running or switching (battle.md, Abilities).
constexpr std::array kTrappers{Ability::ShadowTag, Ability::ArenaTrap, Ability::MagnetPull};

// Battler `b`'s state the engine plays: an ability it plays (battle.md, Abilities), a held item it plays,
// with Klutz only one that does nothing anyway, and only the statuses and conditions measured.
Result<void> playable(const Battler &b, const Data &data, bool doubles) {
	if (!abilityPlayed(b, doubles)) {
		return fail(std::format("battle: ability {} is not played (species {})", b.ability, b.species));
	}
	if (!holdPlayed(b.item, data) || (!holdInert(b.item, data) && b.ability == kKlutz)) {
		return fail(std::format("battle: held items are not played (species {} holds item {})", b.species, b.item));
	}
	if ((b.status & ~(kParalysed | kSleepTurns | kPoisoned | kBurned | kFreezeBit | kBadlyPoisoned | kToxicCounter)) != 0 ||
	    (b.status != 0 && (b.ability == Ability::QuickFeet || b.ability == Ability::MagicGuard))) {
		return fail(std::format("battle: status {:#x} of species {} with ability {} is not played", b.status, b.species,
		                        b.ability));
	}
	constexpr std::uint32_t kPlayedConditions = kConfusionTurns | kCurled | kTrapTurns | kBideLock | kBideTurns | kHeld |
	                                            kIdentified | kFocused | kRecharging | kCursed | kRaging |
	                                            kUproarTurns | kRampageTurns;
	if ((b.condition & ~kPlayedConditions) != 0) {
		return fail(std::format("battle: condition {:#x} of species {} is not played", b.condition, b.species));
	}
	if ((b.moveEffects & ~(kImprisoning | kImprisonSeen | kMagnetRisen | kMudSport | kWaterSport | kAquaRing |
	                       kRooted | kMinimized | kCharged | kSeeded | kSeeder | kInAir | kUnderground |
	                       kDrowsy)) != 0) {
		return fail(std::format("battle: move effects {:#x} of species {} are not played", b.moveEffects, b.species));
	}
	if ((b.counters & ~(kRiseTurns | kMimicked)) != 0) {
		return fail(std::format("battle: counters {:#x} of species {} are not played", b.counters, b.species));
	}
	return {};
}

// The target of a battler that is not asked: itself in Bide's turns; while recharging, the foe across, as the
// recharge move takes a foe and the turn is spent before it aims (battle-moves.md, Recharge); in Rollout's
// chain and an uproar, its last choice's (battle-moves.md, Rollout; Uproar).
std::uint8_t lockedTarget(const BattleState &s, std::uint8_t who) {
	const Battler &b = s.battlers[who];
	if (s.rolls[who] != 0 || (b.condition & kUproarTurns) != 0) {
		return s.aimedAt[who];
	}
	if ((b.condition & kRampageTurns) != 0) {
		// the one foe of a single battle (battle-moves.md, Petal Dance)
		return static_cast<std::uint8_t>(who ^ 1);
	}
	return (b.condition & kRecharging) != 0 ? static_cast<std::uint8_t>(who ^ 1) : who;
}

// The move of battler `b`'s choice, if the engine plays it there: a slot with PP (or Bide's, on its later turns), aimed
// at a foe when the move takes one.
Result<const Move *> checked(const BattleState &s, std::uint8_t b, const Choice &c, const Data &data) {
	const Battler &self = s.battlers[b];
	if (c.slot == kStruggleSlot && struggles(self)) {
		return moveOf(data, raw(MoveId::Struggle));
	}
	const bool biding = lockedSlot(self, data) == c.slot;  // Bide's later turns or a recharge: PP not needed
	if (c.slot >= self.moves.size() || self.moves[c.slot] == 0 || (self.pp[c.slot] == 0 && !biding)) {
		return fail(std::format("battle: battler {} has no usable move in slot {}", b, c.slot));
	}
	if (auto p = played(self.moves[c.slot], data); !p) {
		return std::unexpected(p.error());
	}
	if (imprisoned(s, b, self.moves[c.slot])) {
		return fail(std::format("battle: battler {}'s move in slot {} is blocked by Imprison", b, c.slot));
	}
	const Move &move = data.moves[self.moves[c.slot]];
	if (s.disabled[b] != 0 && self.moves[c.slot] == s.disabled[b]) {
		return fail(std::format("battle: battler {}'s move in slot {} is barred by Disable", b, c.slot));
	}
	if (s.taunted[b] != 0 && move.power == 0) {
		return fail(std::format("battle: battler {}'s move in slot {} is barred by Taunt", b, c.slot));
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

// The battlers sorted by speed (battle.md, Turn order; battle-doubles.md, Double battles: sorting by speed):
// from 0, 1, ..., every pair i < j in turn; the later goes first when it stands and the earlier has fainted,
// or else at a higher priority, or else when it is faster, and an exact tie between two standing or two
// fainted battlers draws, the later first on an odd draw. `priority` empty: by speed alone. Battlers past the
// battle's count keep their places.
std::array<std::uint8_t, 4> sortForTurn(BattleState &state, const std::array<int, 4> &priority) {
	noteSpeeds(state);
	std::array<std::uint8_t, 4> order = kInOrder;
	for (std::size_t i = 0; i < state.count; ++i) {
		for (std::size_t j = i + 1; j < state.count; ++j) {
			const std::uint8_t a = order[i], c = order[j];
			const bool aUp = standing(state, a), cUp = standing(state, c);
			const std::uint32_t sa = turnSpeed(state, a), sc = turnSpeed(state, c);
			if (aUp != cUp) {
				if (cUp) {
					std::swap(order[i], order[j]);
				}
			} else if (priority[c] != priority[a]) {
				if (priority[c] > priority[a]) {
					std::swap(order[i], order[j]);
				}
			} else if (sc > sa || (sc == sa && (state.rng.next() & 1) != 0)) {
				std::swap(order[i], order[j]);
			}
		}
	}
	return order;
}

// The weathers that cost HP at each turn's end, and who is spared: a battler of these types, or with this
// ability (battle-moves.md, Sandstorm; Rain Dance and Hail).
struct WeatherLoss {
	Weather weather;
	std::array<Type, 3> spared;
	Ability shelter;
};
constexpr std::array<WeatherLoss, 2> kWeatherLosses{{
	{Weather::Sand, {Type::Rock, Type::Ground, Type::Steel}, Ability::SandVeil},
	{Weather::Hail, {Type::Ice, Type::Ice, Type::Ice}, Ability::SnowCloak},
}};

// The weather's step at the turn's end, before every battler's (battle-moves.md, Sandstorm; Sunny Day; Rain
// Dance and Hail): its count falls, and at 0 it stops; else sand and hail take a sixteenth of the maximum HP,
// at least 1, from each battler standing that is not of a type spared and has neither the sheltering ability
// nor Magic Guard. A faint from it is refused. Sun and rain hurt nobody; the abilities that work in a weather
// are refused while it is up.
Result<void> weatherStep(BattleState &state, Turn &turn) {
	for (std::uint8_t b = 0; b < state.count; ++b) {
		if (weatherAbility(state.weather, state.battlers[b].ability)) {
			return fail(std::format("battle: ability {} in weather {} is not measured",
			                        state.battlers[b].ability, static_cast<int>(state.weather)));
		}
	}
	if (state.weatherLeft == 0) {
		return {};
	}
	if (--state.weatherLeft == 0) {
		state.weather = Weather::None;
		return {};
	}
	const Weather w = weatherAt(state);
	const auto *loss = std::ranges::find(kWeatherLosses, w, &WeatherLoss::weather);
	if (loss == kWeatherLosses.end()) {
		return {};
	}
	for (std::uint8_t b = 0; b < state.count; ++b) {
		Battler &x = state.battlers[b];
		const bool spared = std::ranges::any_of(x.types, [&](std::uint8_t t) {
			return std::ranges::any_of(loss->spared, [t](Type s) { return t == raw(s); });
		});
		if (x.hp == 0 || spared || x.ability == loss->shelter || x.ability == Ability::MagicGuard) {
			continue;
		}
		const auto lost = static_cast<std::uint16_t>(std::max(x.maxHp / kSandShare, 1));
		if (lost >= x.hp) {
			return fail(std::format("battle: battler {} fainting in weather {} is not measured", b,
			                        static_cast<int>(w)));
		}
		x.hp = static_cast<std::uint16_t>(x.hp - lost);
		turn.sanded[b] = lost;
	}
	return {};
}

// Uproar's step at the turn's end (battle-moves.md, Uproar): its turns fall by 1, and at 0 it ends. A battler
// asleep while one runs, and an uproar whose user did not hit this turn, are refused: the waking and the
// early end are not measured.
Result<void> uproarStep(BattleState &state, const Turn &turn) {
	for (std::uint8_t b = 0; b < state.count; ++b) {
		Battler &x = state.battlers[b];
		if ((x.condition & kUproarTurns) == 0) {
			continue;
		}
		const auto asleep = [](const Battler &y) { return y.hp > 0 && (y.status & kSleepTurns) != 0; };
		if (std::ranges::any_of(std::span(state.battlers).first(state.count), asleep)) {
			return fail("battle: a battler asleep during an uproar is not measured");
		}
		if (!std::ranges::any_of(turn.actions, [b](const Action &a) { return a.battler == b && a.hit; })) {
			return fail(
				std::format("battle: battler {}'s uproar without a hit this turn is not measured", b));
		}
		x.condition -= kUproarTurn;
	}
	return {};
}

// Petal Dance's step at the turn's end (battle-moves.md, Petal Dance): its turns fall by 1. Kept from
// moving this turn, the lock ends there; at 0 a battler not confused, without Own Tempo, is confused for a
// draw % 4 + 2 turns. One asleep at the turn's end, and two in its turns at once (the game goes in speed
// order), are refused.
Result<void> rampageStep(BattleState &state, const Turn &turn) {
	const auto rampaging = [](const Battler &y) { return (y.condition & kRampageTurns) != 0; };
	if (std::ranges::count_if(std::span(state.battlers).first(state.count), rampaging) > 1) {
		return fail("battle: two battlers in Petal Dance's turns at once are not measured");
	}
	for (std::uint8_t b = 0; b < state.count; ++b) {
		Battler &x = state.battlers[b];
		if ((x.condition & kRampageTurns) == 0) {
			continue;
		}
		if ((x.status & kSleepTurns) != 0) {
			return fail(std::format("battle: battler {} asleep in Petal Dance's turns is not measured", b));
		}
		x.condition -= kRampageTurn;
		if (!std::ranges::any_of(turn.actions, [b](const Action &a) { return a.battler == b; })) {
			x.condition &= ~kRampageTurns;
			continue;
		}
		if ((x.condition & kRampageTurns) != 0 || (x.condition & kConfusionTurns) != 0 ||
		    x.ability == Ability::OwnTempo) {
			continue;
		}
		x.condition |= state.rng.next() % kLengthSpan + kConfusionShortest;
	}
	return {};
}

// Yawn's drowsy count at the turn's end (battle-moves.md, Yawn): 1 off; at 0 a battler with no status falls
// asleep, one draw for its turns, 2 to 5. Two falling asleep at one end, or one in Bounce or Dig, are refused.
Result<void> drowsyStep(BattleState &state, const Data &data) {
	int asleep = 0;
	for (std::uint8_t b = 0; b < state.count; ++b) {
		Battler &x = state.battlers[b];
		if ((x.moveEffects & kDrowsy) == 0 || x.hp == 0) {
			continue;
		}
		x.moveEffects -= kDrowsyTurn;
		if ((x.moveEffects & kDrowsy) != 0 || x.status != 0) {
			continue;
		}
		if (++asleep > 1 || airborne(x, data) || underground(x, data) ||
		    std::ranges::any_of(state.battlers, [](const Battler &y) { return (y.condition & kUproarTurns) != 0; })) {
			return fail(std::format("battle: battler {} falling asleep from Yawn beside another, in an uproar or in "
			                        "Bounce or Dig is not measured", b));
		}
		x.status = state.rng.next() % kLengthSpan + kSleepShortest;
	}
	return {};
}

// Leech Seed's loss at the turn's end, after the held items and before poison: an eighth of the maximum HP,
// at least 1, to the battler in the seeder's slot while it stands; none with Magic Guard (battle-moves.md,
// Leech Seed).
Result<void> sapped(BattleState &state, std::uint8_t b, Turn &turn) {
	Battler &x = state.battlers[b];
	const auto seeder = static_cast<std::uint8_t>(x.moveEffects & kSeeder);
	if ((x.moveEffects & kSeeded) == 0 || x.hp == 0 || x.ability == Ability::MagicGuard || !standing(state, seeder)) {
		return {};
	}
	Battler &gainer = state.battlers[seeder];
	if (x.ability == Ability::LiquidOoze) {
		return fail("battle: Leech Seed at Liquid Ooze is not measured");
	}
	const auto loss = static_cast<std::uint16_t>(std::max(x.maxHp / kSeedShare, 1));
	if (loss >= x.hp) {
		return fail(std::format("battle: battler {} fainting from Leech Seed is not measured", b));
	}
	x.hp = static_cast<std::uint16_t>(x.hp - loss);
	turn.sapped[b] = loss;
	gainer.hp = static_cast<std::uint16_t>(std::min<std::uint32_t>(gainer.hp + loss, gainer.maxHp));
	return {};
}

// Poison and burn, then a hold, at the turn's end, with no draw (battle.md, Burn and poison; battle-moves.md,
// Wrap and Bind), and the Future Sight's landing (its place in the order is a guess), and the lasting
// effects' turns (battle-moves.md, Lucky Chant; Lock-On).
Result<void> endOfTurn(BattleState &state, const Data &data, Turn &turn) {
	// An ability that acts with a status gained this turn, as Shed Skin's draw here (battle.md, Abilities).
	for (std::uint8_t b = 0; b < state.count; ++b) {
		if (standing(state, b) && !abilityPlayed(state.battlers[b], state.count == kDoubleCount)) {
			return fail(std::format("battle: ability {} with a status is not played",
			                        state.battlers[b].ability));
		}
	}
	if (auto r = weatherStep(state, turn); !r) {
		return r;
	}
	for (std::uint8_t b = 0; b < state.count; ++b) {
		Battler &x = state.battlers[b];
		// Aqua Ring heals before the losses (battle-moves.md, Aqua Ring).
		if ((x.moveEffects & kAquaRing) != 0 && x.hp > 0) {
			turn.ringed[b] = std::min<std::uint16_t>(std::max<std::uint16_t>(x.maxHp / kAquaRingShare, 1), x.maxHp - x.hp);
			x.hp = static_cast<std::uint16_t>(x.hp + turn.ringed[b]);
		}
		// Ingrain's roots heal next, with no draw (battle-moves.md, Ingrain).
		if ((x.moveEffects & kRooted) != 0 && x.hp > 0) {
			const auto rooted =
				std::min<std::uint16_t>(std::max<std::uint16_t>(x.maxHp / kIngrainShare, 1), x.maxHp - x.hp);
			turn.ringed[b] = static_cast<std::uint16_t>(turn.ringed[b] + rooted);
			x.hp = static_cast<std::uint16_t>(x.hp + rooted);
		}
		// The held items' check comes after Aqua Ring, before the losses (battle-moves.md, Held items).
		turn.berried[b] = static_cast<std::uint16_t>(turn.berried[b] + heldHeal(state, b, data));
		if (auto r = sapped(state, b, turn); !r) {
			return r;
		}
		const std::uint16_t lost = residual(x);
		turn.residual[b] = std::min(lost, x.hp);
		x.hp = static_cast<std::uint16_t>(x.hp - turn.residual[b]);
		if (turn.residual[b] > 0) {
			if (auto r = knockedOut(state, b, data, turn); !r) {
				return r;
			}
		}
		// A curse's loss comes after poison and a burn (battle-moves.md, Curse).
		if ((x.condition & kCursed) != 0 && x.hp > 0 && x.ability != Ability::MagicGuard) {
			const auto loss = static_cast<std::uint16_t>(std::max(x.maxHp / kCurseLossShare, 1));
			if (loss >= x.hp) {
				return fail(std::format("battle: battler {} fainting from a curse is not measured", b));
			}
			x.hp = static_cast<std::uint16_t>(x.hp - loss);
			turn.cursed[b] = loss;
		}
		auto squeezed = squeeze(x);
		if (!squeezed) {
			return std::unexpected(squeezed.error());
		}
		if (*squeezed >= x.hp && *squeezed > 0) {
			return fail(std::format("battle: battler {} fainting from a hold is not measured", b));
		}
		x.hp = static_cast<std::uint16_t>(x.hp - *squeezed);
		turn.squeezed[b] = *squeezed;
		if ((x.condition & kTrapTurns) == 0) {
			state.trapper[b] = kNoBattler;
		}
	}
	// Petal Dance's step comes after the losses and before Yawn's (battle-moves.md, Petal Dance).
	if (auto r = rampageStep(state, turn); !r) {
		return r;
	}
	// Yawn's sleep comes after the losses and before Future Sight's landing (battle-moves.md, Yawn).
	if (auto r = drowsyStep(state, data); !r) {
		return r;
	}
	if (auto r = foreseenLanding(state, data, turn); !r) {
		return r;
	}
	for (auto &side : state.screens) {  // battle-moves.md, Reflect and Light Screen
		for (std::uint8_t &left : side) {
			if (left != 0) {
				--left;
			}
		}
	}
	for (std::uint8_t &left : state.safeguard) {  // after the screens (battle-moves.md, Safeguard)
		if (left != 0) {
			--left;
		}
	}
	for (std::uint8_t &left : state.tailwind) {  // `guess`: after Safeguard (battle-moves.md, Tailwind)
		if (left != 0) {
			--left;
		}
	}
	// Encore's count (battle-moves.md, Encore): 0 when its move left the slot or ran out of PP; at 0 the next
	// end frees it.
	for (std::uint8_t b = 0; b < state.encored.size(); ++b) {
		if (b >= state.count || state.encored[b] == 0 || !standing(state, b)) {
			continue;
		}
		const Battler &x = state.battlers[b];
		std::uint8_t &left = state.encoreLeft[b];
		if (x.moves[state.encoreSlot[b]] != state.encored[b] || x.pp[state.encoreSlot[b]] == 0) {
			left = 0;
		}
		if (left != 0) {
			--left;
		} else {
			state.encored[b] = 0;
		}
	}
	// Charge's turns (battle-moves.md, Charge): at 0 its mark goes.
	for (std::uint8_t b = 0; b < state.charged.size(); ++b) {
		std::uint8_t &left = state.charged[b];
		if (b < state.count && left != 0 && standing(state, b) && --left == 0) {
			state.battlers[b].moveEffects &= ~kCharged;
		}
	}
	// Disable's count (battle-moves.md, Disable): at once 0 when the move is gone; lowered while not 0; at 0
	// the bar goes.
	for (std::uint8_t b = 0; b < state.disabled.size(); ++b) {
		if (b >= state.count || state.disabled[b] == 0 || !standing(state, b)) {
			continue;
		}
		std::uint8_t &left = state.disableLeft[b];
		if (!std::ranges::contains(state.battlers[b].moves, state.disabled[b])) {
			left = 0;
		}
		if (left != 0) {
			--left;
		} else {
			state.disabled[b] = 0;
		}
	}
	for (std::uint8_t b = 0; b < state.taunted.size(); ++b) {  // battle-moves.md, Taunt
		std::uint8_t &left = state.taunted[b];
		if (b < state.count && left != 0 && standing(state, b)) {
			--left;
		}
	}
	if (state.gravity != 0) {  // battle-moves.md, Gravity
		--state.gravity;
	}
	for (std::uint8_t &left : state.chant) {
		if (left != 0) {
			--left;
		}
	}
	if (auto r = uproarStep(state, turn); !r) {
		return r;
	}
	for (std::size_t b = 0; b < std::min<std::size_t>(state.count, std::size(state.locked)); ++b) {
		if (state.locked[b] != 0 && --state.locked[b] == 0) {
			state.lockedBy[b] = kNoBattler;
		}
	}
	state.followed.fill(kNoBattler);  // Follow Me lasts the turn (battle-moves.md, Follow Me)
	// Magnet Rise's turns (battle-moves.md, Magnet Rise): at 0 its bit goes.
	for (std::size_t b = 0; b < std::min<std::size_t>(state.count, std::size(state.battlers)); ++b) {
		Battler &x = state.battlers[b];
		if ((x.counters & kRiseTurns) != 0 && ((x.counters -= kRiseTurn) & kRiseTurns) == 0) {
			x.moveEffects &= ~kMagnetRisen;
		}
	}
	return {};
}

// The moves of a turn (battle.md, Turn order; battle-doubles.md, Double battles: a whole turn): the order by
// priority and speed, the opening draws, each battler's move after a sort by speed, the end of the turn, and
// its closing draws: two sorts, a pass, a sort. A single battle ends at a faint (battle.md, Fainting); a
// double one waits for the player's member when one of its battlers is down with one left (battle-doubles.md,
// Double battles: a replacement).
// The turn's end after every battler acted: end-of-turn effects, the sorts the game makes, and a replacement wait.
Result<void> closeTurn(BattleState &state, const Data &data, Turn &turn) {
	(void)sortBySpeed(state);
	// The end-of-turn effects come after the first sort: Future Sight's accuracy draw falls between the two
	// (battle-moves.md, Future Sight).
	if (auto r = endOfTurn(state, data, turn); !r) {
		return r;
	}
	(void)sortBySpeed(state);
	for (std::uint8_t b : {std::uint8_t{0}, std::uint8_t{2}}) {
		// A multi battle's partner has no member to send (battle-doubles.md, Multi battles).
		const bool replaceable = b == 0 || !state.multi;
		if (b < state.count && replaceable && !standing(state, b) && state.playerReserves > 0) {
			state.replacing = b;
			// The game sorts twice more and waits for the member (battle-doubles.md, Double battles: a
			// replacement); in a multi battle it waits at once (battle-doubles.md, Multi battles).
			if (!state.multi) {
				(void)sortBySpeed(state);
				(void)sortBySpeed(state);
			}
			state.turns += 1;
			return {};
		}
	}
	pass(state);
	(void)sortBySpeed(state);
	state.turns += 1;
	return {};
}

Result<void> fight(BattleState &state, const std::array<Choice, 4> &choice, const Data &data, Turn &turn) {
	for (std::size_t b = 0; b < turn.opened.size(); ++b) {
		turn.opened[b] = state.battlers[b].hp;
	}
	std::array<int, 4> priority{};
	for (std::uint8_t b = 0; b < state.count; ++b) {
		if (standing(state, b)) {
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
		const std::uint16_t chosen = moveIn(x, choice[b].slot);
		const bool rage = chosen < data.moves.size() && data.moves[chosen].effect == raw(Effect::Rage);
		if ((x.condition & kRaging) != 0 && !rage) {
			x.condition &= kRaging;
		}
	}
	const auto order = sortForTurn(state, priority);
	opening(state);
	// The battlers with an action as the turn's moves start, and those still to act (battle-moves.md, Protect
	// and Detect).
	std::array<bool, 4> acting{};
	std::uint8_t left = 0;
	for (std::uint8_t b = 0; b < state.count; ++b) {
		turn.pending[b] = standing(state, b) ? moveIn(state.battlers[b], choice[b].slot) : std::uint16_t{0};
		acting[b] = standing(state, b);
		left = static_cast<std::uint8_t>(left + (acting[b] ? 1 : 0));
	}
	for (std::uint8_t i = 0; i < state.count; ++i) {
		const std::uint8_t who = order[i];
		turn.pending[who] = 0;
		turn.left[who] = left;
		left = static_cast<std::uint8_t>(left - (acting[who] ? 1 : 0));
		const auto speedOrder = sortBySpeed(state);
		if (!standing(state, who)) {
			// a battler down still reaches the move's end (battle-doubles.md, Double battles: a whole turn)
			pass(state);
			continue;
		}
		// Rage's mark goes as a battler that chose another move acts (battle-moves.md, Rage).
		const std::uint16_t chosen = moveIn(state.battlers[who], choice[who].slot);
		if (chosen >= data.moves.size() || data.moves[chosen].effect != raw(Effect::Rage)) {
			state.battlers[who].condition &= ~kRaging;
		}
		const std::size_t from = turn.actions.size();
		if (auto r = act(state, who, choice[who], data, speedOrder, turn); !r) {
			return r;
		}
		afterMove(state, who, from, data, turn);
		if (state.count == 2 && who == 0 && !turn.actions.empty() && turn.actions.back().battler == 0) {
			state.lastMove = turn.actions.back().move;  // missed or not
			state.lastMoveUnknown = false;
		}
		if (state.ran) {
			state.turns += 1;  // a move ended the battle: no more draws (battle-moves.md, Roar and Whirlwind)
			return {};
		}
		if (faintEnds(state)) {
			const std::uint8_t other = order[1];
			const Battler &mover = state.battlers[other];
			const bool layer = choice[other].slot < mover.moves.size() &&
			                   data.moves[mover.moves[choice[other].slot]].effect == raw(Effect::ToxicSpikes);
			if (i == 0 && turn.hurtItself[who] && layer) {
				// Toxic Spikes lands on the side with its target down (battle-moves.md, Toxic Spikes).
				if (state.toxicSpikes[(other + 1u) % kSides] == kToxicSpikesMost) {
					return fail("battle: Toxic Spikes failing after its target knocked itself out is not "
					            "measured");
				}
				if (auto r = act(state, other, choice[other], data, speedOrder, turn); !r) {
					return r;
				}
			} else if (i == 0 && turn.hurtItself[who]) {
				moveAtNothing(state, other, choice[other], turn);
			} else if (i == 0) {
				state.rng.next();  // the fainted side's action, not made
				// A first mover down by its own Memento leaves the other's PP spent (battle-moves.md, Memento);
				// one down by its crash or recoil does not.
				if (!standing(state, who) && chosen < data.moves.size() &&
				    data.moves[chosen].effect == raw(Effect::Memento)) {
					moveAtNothing(state, other, choice[other], turn);
				}
			}
			state.rng.next();  // the turn's end
			state.turns += 1;
			return {};
		}
		// A multi battle is lost when the player's own battler is down with no member left, the partner's standing or
		// not (battle-doubles.md, Multi battles).
		const bool playerDown = state.multi ? !standing(state, 0) && state.playerReserves == 0
		                                    : !standing(state, 0) && !standing(state, 2);
		const bool enemyDown = !standing(state, 1) && !standing(state, 3);
		if (!state.multi && playerDown && state.playerReserves > 0 && !enemyDown) {
			return fail("battle: both player battlers down with a member left is not measured");
		}
		if (playerDown || enemyDown) {
			state.over = true;  // what the game draws after the last faint is not known
			state.turns += 1;
			return {};
		}
	}
	return closeTurn(state, data, turn);
}

}  // namespace

namespace {

// The player's run, after the enemy's choice (battle.md, Running).
Result<Turn> run(BattleState &state, std::uint8_t enemySlot, const Data &data, Turn turn) {
	const Battler &self = state.battlers[0], &foe = state.battlers[1];
	if (self.stages[Speed] != kNeutralStage || foe.stages[Speed] != kNeutralStage) {
		return fail("battle: running with a speed stage is not measured");
	}
	if (self.speed == foe.speed) {
		return fail("battle: running at equal speeds is not measured");
	}
	if ((self.moveEffects & kRooted) != 0) {
		return fail("battle: running while rooted by Ingrain is not measured");
	}
	if ((self.condition & kHeld) != 0 && self.ability != Ability::RunAway) {
		// it cannot escape and is asked again: no turn, the enemy's choice drawn (battle-moves.md, Mean Look)
		return turn;
	}
	BattleState next = state;
	opening(next);
	bool away = self.ability == Ability::RunAway || self.speed > foe.speed;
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
	if (auto r = alone(next, 1, enemySlot, data, turn); !r) {
		return std::unexpected(r.error());
	}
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
	if (auto r = alone(next, 1, enemySlot, data, turn); !r) {
		return std::unexpected(r.error());
	}
	state = std::move(next);
	return turn;
}

}  // namespace

namespace {

// A ball's catch value, or why it cannot be thrown; checked before the enemy's choice draws.
Result<std::uint32_t> throwable(const BattleState &state, std::uint16_t ball, const Data &data) {
	const Battler &self = state.battlers[0], &foe = state.battlers[1];
	if (self.speed == foe.speed || self.stages[Speed] != kNeutralStage || foe.stages[Speed] != kNeutralStage) {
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
	opening(next);
	Turn::Throw t{.ball = ball};
	if (ball != kMasterBall && value >= 255) {
		t.shakes = 4;
	} else {
		const std::uint16_t below = ball == kMasterBall ? 0x4103 : shakeThreshold(value);
		while (t.shakes < 4 && next.rng.next() < below) {
			++t.shakes;
		}
	}
	t.caught = ball == kMasterBall || t.shakes == 4;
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
	opening(next);
	return enemyAlone(state, std::move(next), enemySlot, data, std::move(turn));
}

}  // namespace

namespace {

// The player's switch, after the enemy's choice (battle.md, Switching): the newcomer in, one pair, the enemy's move.
Result<Turn> switched(BattleState &state, const Battler &newcomer, std::uint8_t enemySlot, const Data &data, Turn turn) {
	state.lastMoveUnknown = true;
	BattleState next = state;
	opening(next);
	const bool pursued = next.battlers[1].moves[enemySlot] < data.moves.size() &&
	                     data.moves[next.battlers[1].moves[enemySlot]].effect == Effect::Pursuit;
	if (pursued) {
		if (auto r = pursue(next, 1, enemySlot, 0, data, turn); !r) {
			return std::unexpected(r.error());
		}
	}
	next.battlers[0] = newcomer;
	next.battlers[0].stages.fill(kNeutralStage);
	unlock(next, 0);
	next.battlers[0].condition = 0;
	next.battlers[0].moveEffects = 0;
	next.battlers[0].counters = 0;
	let(next, 0);
	intimidate(next, 0);
	next.trapper[0] = kNoBattler;
	next.rng.next();  // the newcomer's ability pass
	next.rng.next();
	if (pursued) {
		next.rng.next();  // the turn's end, as after a move
		next.rng.next();
		next.turns += 1;
	} else if (auto r = alone(next, 1, enemySlot, data, turn); !r) {
		return std::unexpected(r.error());
	}
	state = std::move(next);
	return turn;
}

}  // namespace

namespace {

// The player's move after the reserve `index` comes in, as the player's own switch the other way round (battle.md,
// The trainer's switch out): the turn's opening draws, the newcomer's ability pass, the player's move, the closing pair.
Result<Turn> enemySwitched(BattleState &state, std::size_t index, std::uint8_t playerSlot, const Data &data, Turn turn) {
	BattleState next = state;
	const Battler &newcomer = next.reserve[index];
	if (hazardous(next, 1)) {
		return fail("battle: the trainer's switch out onto Stealth Rock or Toxic Spikes is not measured");
	}
	if (next.battlers[0].speed == next.battlers[1].speed || next.battlers[0].speed == newcomer.speed) {
		return fail("battle: the trainer's switch out at equal speeds is not measured");
	}
	opening(next);
	const std::uint8_t member = next.reserveMember[index];
	swapIn(next, 1, index);
	next.rng.next();  // the newcomer's ability pass
	next.rng.next();
	if (auto r = alone(next, 0, playerSlot, data, turn); !r) {
		return std::unexpected(r.error());
	}
	if (!turn.actions.empty() && turn.actions.back().battler == 0) {
		next.lastMove = turn.actions.back().move;
	}
	turn.enemySwitched = member;
	state = std::move(next);
	return turn;
}

}  // namespace

namespace {

// `newcomer` out on `side`: stages neutral, and nothing of the one before it kept.
void enter(BattleState &state, const Battler &newcomer, std::uint8_t side) {
	state.battlers[side] = newcomer;
	state.battlers[side].stages.fill(kNeutralStage);
	unlock(state, side);
	state.battlers[side].condition = 0;
	state.battlers[side].moveEffects = 0;
	state.battlers[side].counters = 0;
	let(state, side);
	intimidate(state, side);
	state.trapper[side] = kNoBattler;
	if (side == 1) {
		state.lastMove = 0;
		state.lastMoveUnknown = false;
	}
}

}  // namespace

Result<void> sendIn(BattleState &state, const Battler &newcomer, std::uint8_t side) {
	if (side > 1 || (side == 1 && state.kind != Kind::Trainer) || !state.over || state.ran ||
	    state.battlers[side].hp != 0 || state.battlers[1 - side].hp == 0 || newcomer.hp == 0) {
		return fail("battle: a Pokémon is sent in only after its side's fainted, to one able to fight");
	}
	if (state.rocks[side]) {
		return fail("battle: a Pokémon sent in onto Stealth Rock in a single battle is not measured");
	}
	enter(state, newcomer, side);
	if (auto r = spikesIn(state, side); !r) {
		return r;
	}
	state.over = false;
	state.rng.next();  // its ability pass
	state.rng.next();
	return {};
}

Result<void> shiftIn(BattleState &state, const Battler &newcomer) {
	if (state.kind != Kind::Trainer || state.over || newcomer.hp == 0) {
		return fail("battle: a free switch is made only in a trainer battle that goes on, to one able to fight");
	}
	if (hazardous(state, 0)) {
		return fail("battle: a free switch onto Stealth Rock or Toxic Spikes is not measured");
	}
	enter(state, newcomer, 0);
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

namespace {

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
		const Battler &self = state.battlers[0], &foe = state.battlers[1];
		if (self.speed == foe.speed || self.stages[Speed] != kNeutralStage || foe.stages[Speed] != kNeutralStage) {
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
	if (input.switchTo && (state.battlers[0].moveEffects & kRooted) != 0) {
		return fail("battle: a switch while rooted by Ingrain is not measured");
	}
	if (input.switchTo && (state.battlers[0].condition & kHeld) != 0) {
		return fail("battle: a switch while held by Mean Look is not measured");
	}
	if (input.switchTo && hazardous(state, 0)) {
		return fail("battle: a switch onto Stealth Rock or Toxic Spikes is not measured");
	}
	// Shadow Tag, Arena Trap and Magnet Pull keep a foe from running or switching (battle.md, Abilities)
	const auto foeAbility = static_cast<Ability>(state.battlers[1].ability);
	if ((input.run || input.switchTo) && std::ranges::contains(kTrappers, foeAbility)) {
		return fail("battle: a run or a switch beside Shadow Tag, Arena Trap or Magnet Pull is not measured");
	}
	if (input.switchTo && (input.run || state.kind == Kind::Trainer || input.switchTo->hp == 0)) {
		return fail("battle: a switch is played only alone, in a wild battle, to a Pokémon able to fight");
	}
	if (!input.run && !input.switchTo && !input.ball && !input.heal && !struggles(state.battlers[0]) &&
	    (input.player[0].slot > 3 || !usable(state.battlers[0], input.player[0].slot))) {
		return fail(std::format("battle: the player's slot {} has no move with PP", input.player[0].slot));
	}
	for (std::uint8_t i = 0; i < state.count; ++i) {
		const Battler &b = state.battlers[i];
		if (auto r = playable(b, data, false); !r) {
			return std::unexpected(r.error());
		}
		if ((b.status != 0 || (b.condition & ~kHeld) != 0) && actions > 0) {
			return fail("battle: a run, a switch, a ball or an item with a status condition is not measured");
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
	std::optional<std::size_t> enemySwitch;
	// A battler in Bide's turns or recharging is not asked: its AI makes no draw (battle-moves.md, Bide;
	// Recharge).
	const auto enemyLocked = lockedSlot(state.battlers[1], data);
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
		return enemySwitched(state, *enemySwitch, input.player[0].slot, data, std::move(turn));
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
		return thrown(state, *input.ball, *value, enemySlot, data, std::move(turn));
	}
	if (input.switchTo) {
		return switched(state, *input.switchTo, enemySlot, data, std::move(turn));
	}
	std::array<Choice, 4> choice{};
	// With no move that has PP, the player's battler struggles whatever it chose (battle-moves.md, Struggle).
	const std::uint8_t playerSlot = struggles(state.battlers[0]) ? kStruggleSlot : input.player[0].slot;
	choice[0] = {.slot = lockedSlot(state.battlers[0], data).value_or(playerSlot), .target = 1,
	             .passTo = input.player[0].passTo};
	choice[1] = {.slot = enemySlot, .target = 0};
	if (auto r = fight(state, choice, data, turn); !r) {
		return std::unexpected(r.error());
	}
	return turn;
}

}  // namespace

namespace {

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

}  // namespace

Result<void> marshFleeTest(BattleState &state, const Data &data) {
	const Battler &foe = state.battlers[1];
	if (foe.species >= data.species.size()) {
		return fail(std::format("battle: no species {}", foe.species));
	}
	const std::uint32_t flee = marshShare(data.species[foe.species].safariFlee, state.marshFlee);
	state.fleeing = state.rng.next() % kFleeRoll <= flee;
	return {};
}

namespace {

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
	(void)sortBySpeed(next);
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
		const auto value =
			catchValue(foe, kSafariBall, marshShare(data.species[foe.species].catchRate, next.marshCatch), 0);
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
		m.pick = static_cast<std::uint8_t>(next.rng.next() % kPicks);
		moveByte(next, thrown->always, thrown->alwaysStep);
		if (m.pick != 0) {
			moveByte(next, thrown->chance, thrown->chanceStep);
		}
	}
	(void)sortBySpeed(next);
	if (!next.over && next.fleeing) {
		m.fled = next.over = true;
	}
	if (!next.over) {
		(void)sortBySpeed(next);
		(void)sortBySpeed(next);
		next.rng.next();  // the closing pair, as a battle's start makes (battle.md, The Great Marsh's battle)
		next.rng.next();
		(void)sortBySpeed(next);
		if (auto r = marshFleeTest(next, data); !r) {
			return std::unexpected(r.error());
		}
	}
	m.balls = next.balls;
	turn.marsh = m;
	state = std::move(next);
	return turn;
}

// A double battle's turn before the fight: what it does not play, and the enemies' choices.
Result<Turn> stepDouble(BattleState &state, const TurnInput &input, const Data &data) {
	if (state.replacing != kNoBattler) {
		return fail(std::format("battle: battler {} waits for a member to come in", state.replacing));
	}
	if (input.run || input.switchTo || input.ball || input.heal || input.enemySlot) {
		return fail("battle: a run, a switch, a ball, an item or a forced enemy move in a double battle is not played");
	}
	std::uint8_t down = 0;
	for (std::uint8_t b = 0; b < state.count; ++b) {
		if (!standing(state, b)) {
			++down;
		} else if (auto r = playable(state.battlers[b], data, true); !r) {
			return std::unexpected(r.error());
		}
	}
	if (down > 2) {
		return fail("battle: three battlers down is not measured");
	}
	Turn turn;
	std::array<Choice, 4> choice{input.player[0], {}, input.player[1], {}};
	for (std::uint8_t b : {std::uint8_t{0}, std::uint8_t{2}}) {
		if (const auto locked = lockedSlot(state.battlers[b], data)) {
			choice[b] = {.slot = *locked, .target = lockedTarget(state, b)};
		} else if (state.encored[b] != 0 && standing(state, b)) {
			choice[b].slot = state.encoreSlot[b];  // Encore holds the slot (battle-moves.md, Encore)
		}
	}
	// The AI chooses for battlers 1, 2 and 3 in that order; battler 2 is the AI's only in a multi battle (battle.md,
	// Multi battles).
	for (std::uint8_t e : {std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{3}}) {
		const bool partner = e == 2;
		if (!standing(state, e) || (partner && !state.multi)) {
			continue;
		}
		if (const auto locked = lockedSlot(state.battlers[e], data)) {
			// Not asked: no AI draw (battle-moves.md, Bide; Recharge).
			choice[e] = {.slot = *locked, .target = lockedTarget(state, e)};
		} else if (state.encored[e] != 0) {
			// Not asked under Encore either (battle-moves.md, Encore).
			choice[e] = {.slot = state.encoreSlot[e], .target = state.aimedAt[e]};
		} else {
			auto c = chooseEnemy(state, e, data);
			if (!c) {
				return std::unexpected(c.error());
			}
			choice[e] = *c;
		}
		if (partner) {
			turn.partner = choice[e];
		} else {
			turn.enemy[e / 2] = choice[e];
		}
	}
	if (auto r = fight(state, choice, data, turn); !r) {
		return std::unexpected(r.error());
	}
	return turn;
}

}  // namespace

std::array<std::uint8_t, 4> sortBySpeed(BattleState &state) {
	return sortForTurn(state, {});
}

Result<Turn> step(BattleState &live, const TurnInput &input, const Data &data) {
	BattleState state = live;  // a refused turn changes nothing
	if (state.over) {
		return fail("battle: the battle is over");
	}
	auto turn = state.marsh ? stepMarsh(state, input, data)
	            : input.marsh ? Result<Turn>(fail("battle: the Great Marsh's menu outside its battle"))
	            : state.count == 2 ? stepSingle(state, input, data)
	                               : stepDouble(state, input, data);
	if (turn) {
		// Roost's Flying type comes back when the step ends (battle-moves.md, Roost).
		for (std::size_t b = 0; b < state.battlers.size(); ++b) {
			if (const auto kept = std::exchange(state.roosted[b], std::nullopt)) {
				state.battlers[b].types = *kept;
			}
		}
		live = std::move(state);
	}
	return turn;
}

Result<void> aimed(const BattleState &state, std::uint8_t battler, const Choice &choice, const Data &data) {
	if (battler >= state.count) {
		return fail(std::format("battle: no battler {}", battler));
	}
	if (auto m = checked(state, battler, choice, data); !m) {
		return std::unexpected(m.error());
	}
	const bool aimed = choice.slot != kStruggleSlot &&
	                   data.moves[state.battlers[battler].moves[choice.slot]].target == Target::Chosen;
	if (aimed && !standing(state, choice.target)) {
		return fail(std::format("battle: battler {} aims at battler {}, which has fainted", battler, choice.target));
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
	state.battlers[battler] = member;
	let(state, battler);
	intimidate(state, battler);
	state.trapper[battler] = kNoBattler;
	unlock(state, battler);
	state.playerReserves -= 1;
	state.replacing = kNoBattler;
	if (state.toxicSpikes[battler % kSides] != 0) {
		return fail("battle: a member sent in onto Toxic Spikes in a double battle is not measured");
	}
	auto rocked = rocksIn(state, battler, data);  // battle-moves.md, Stealth Rock
	if (!rocked) {
		return std::unexpected(rocked.error());
	}
	state.battlers[battler].hp = static_cast<std::uint16_t>(state.battlers[battler].hp - *rocked);
	pass(state);  // the turn's closing pass
	(void)sortBySpeed(state);
	return {};
}

BattleState begin(Kind kind, const Battler &player, const Battler &enemy, std::uint32_t seed, bool criticals) {
	BattleState s{.kind = kind, .battlers = {player, enemy}, .rng = {seed}, .criticals = criticals};
	intimidate(s, 0);  // the leads' Intimidate before the first choice (battle.md, Abilities)
	intimidate(s, 1);
	noteSpeeds(s);  // the sorts as the battle opens
	const int sorts = player.speed == enemy.speed ? 1 : 0;  // a speed sort before the ability pass and after it
	for (int i = 0; i < 4 + sorts + 2 + sorts; ++i) {  // four as the battle opens, the pass's two
		s.rng.next();
	}
	return s;
}

}  // namespace pt::sim::battle
