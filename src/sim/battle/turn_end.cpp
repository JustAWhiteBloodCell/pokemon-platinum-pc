// Turns: the turn's end: weather, Uproar, rampages, Yawn, drains and the closing steps (battle.md, A whole
// turn).

#include "sim/battle/turn_internal.h"
#include "sim/battle/ai.h"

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
// nor Magic Guard. A faint from it is refused. Sun and rain hurt nobody but Dry Skin's holders (drySkinStep); the
// other abilities that work in a weather are refused while it is up.
// Dry Skin at the turn's end (battle.md, Abilities): in sun a standing holder not underground or under water loses an
// eighth of its maximum HP, at least 1; in rain a holder below its maximum heals an eighth, at least 1. A faint from
// it is refused.
constexpr int kDrySkinShare = 8;
Result<void> drySkinStep(BattleState &state, Weather w, Turn &turn) {
	for (std::uint8_t b = 0; b < state.count; ++b) {
		Battler &x = state.battlers[b];
		if (x.ability != Ability::DrySkin || x.hp == 0) {
			continue;
		}
		const auto share = static_cast<std::uint16_t>(std::max(x.maxHp / kDrySkinShare, 1));
		if (w == Weather::Sun && (x.moveEffects & (kUnderground | kUnderwater)) == 0) {
			if (share >= x.hp) {
				return fail(std::format("battle: battler {} fainting to Dry Skin in sun is not measured", b));
			}
			x.hp = static_cast<std::uint16_t>(x.hp - share);
			turn.sanded[b] = share;
		} else if (w == Weather::Rain && x.hp < x.maxHp) {
			x.hp = static_cast<std::uint16_t>(std::min<int>(x.hp + share, x.maxHp));
		}
	}
	return {};
}

Result<void> weatherStep(BattleState &state, Turn &turn) {
	for (std::uint8_t b = 0; b < state.count; ++b) {
		const std::uint8_t ability = state.battlers[b].ability;
		if (weatherRefused(state.weather, ability, state.count == kDoubleCount)) {
			return fail(std::format("battle: ability {} in weather {} is not measured",
			                        state.battlers[b].ability, static_cast<int>(state.weather)));
		}
	}
	if (state.weatherLeft == 0) {
		return {};
	}
	if (state.weatherLeft != kWeatherEndless && --state.weatherLeft == 0) {
		state.weather = Weather::None;
		return {};
	}
	const Weather w = weatherAt(state);
	const auto *loss = std::ranges::find(kWeatherLosses, w, &WeatherLoss::weather);
	if (loss == kWeatherLosses.end()) {
		return drySkinStep(state, w, turn);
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
		if (++asleep > 1 || airborne(x, data) || underground(x, data) || underwater(x, data) ||
		    std::ranges::any_of(state.battlers, [](const Battler &y) { return (y.condition & kUproarTurns) != 0; })) {
			return fail(std::format("battle: battler {} falling asleep from Yawn beside another, in an uproar or in "
			                        "Bounce or Dig is not measured", b));
		}
		x.status = state.rng.next() % kLengthSpan + kSleepShortest;
	}
	return {};
}

// Perish Song's count at the turn's end, in the turn's order, with no draw (battle-moves.md, Perish Song): 1 off
// while above 0; at 0 the mark goes and the battler faints, the experience as after a hit. In a single battle a
// faint ends the battle, unless the player has a member left, which is then waited for. Both battlers at 0 together in
// a wild battle both faint, one after the other, and the battle ends with no replacement and no experience for the
// fallen fighter. Both at 0 in a trainer battle or with the player's last member, and a trainer's Pokémon with a
// member left, are refused.
Result<void> perishStep(BattleState &state, const Data &data, Turn &turn, const std::array<std::uint8_t, 4> &order) {
	const auto due = [&](std::uint8_t b) {
		return b < state.perish.size() && (state.battlers[b].moveEffects & kPerishing) != 0 &&
		       state.battlers[b].hp != 0 && state.perish[b] == 0;
	};
	const std::size_t last = std::min<std::size_t>(state.count, order.size());
	const auto fainting = std::count_if(order.begin(), order.begin() + static_cast<std::ptrdiff_t>(last), due);
	const bool together = state.count == kSides && fainting > 1;
	if (together && (state.kind != Kind::Wild || state.playerReserves == 0)) {
		return fail("battle: both battlers fainting from Perish Song in a trainer battle or with the player's last "
		            "member is not measured");
	}
	for (std::size_t i = 0; i < last; ++i) {
		const std::uint8_t b = order[i];
		if (b >= state.perish.size() || (state.battlers[b].moveEffects & kPerishing) == 0 ||
		    state.battlers[b].hp == 0) {
			continue;
		}
		if (state.perish[b] != 0) {
			--state.perish[b];
			continue;
		}
		Battler &x = state.battlers[b];
		x.moveEffects &= ~kPerishing;
		x.hp = 0;
		if (state.count == kSides && b == 1 && state.reserves > 0) {
			return fail("battle: a trainer's Pokémon fainting from Perish Song with a member left is not measured");
		}
		if (auto r = knockedOut(state, b, data, turn); !r) {
			return r;
		}
		if (state.count == kSides) {
			// With a member left the player's replacement follows, as after any faint at the turn's end.
			state.over = b == 1 || state.playerReserves == 0 || together;
		}
	}
	return {};
}


// Leech Seed's loss at the turn's end, after the held items and before poison: an eighth of the maximum HP,
// at least 1, to the battler in the seeder's slot while it stands; none with Magic Guard (battle-moves.md,
// Leech Seed).
Result<void> sapped(BattleState &state, std::uint8_t b, const Data &data, Turn &turn) {
	Battler &x = state.battlers[b];
	const auto seeder = static_cast<std::uint8_t>(x.moveEffects & kSeeder);
	if ((x.moveEffects & kSeeded) == 0 || x.hp == 0 || x.ability == Ability::MagicGuard || !standing(state, seeder)) {
		return {};
	}
	Battler &gainer = state.battlers[seeder];
	if (x.ability == Ability::LiquidOoze) {
		return fail("battle: Leech Seed at Liquid Ooze is not measured");
	}
	const auto loss = static_cast<std::uint16_t>(std::min<int>(std::max(x.maxHp / kSeedShare, 1), x.hp));
	if (loss == x.hp && state.count != kSides) {
		return fail(std::format("battle: battler {} fainting from Leech Seed in a double battle is not measured", b));
	}
	x.hp = static_cast<std::uint16_t>(x.hp - loss);
	turn.sapped[b] = loss;
	gainer.hp = static_cast<std::uint16_t>(std::min<std::uint32_t>(gainer.hp + loss, gainer.maxHp));
	return knockedOut(state, b, data, turn);
}

// Poison and burn, then a hold, at the turn's end, with no draw (battle.md, Burn and poison; battle-moves.md,
// Wrap and Bind), and the Future Sight's landing (its place in the order is a guess), and the lasting
// effects' turns (battle-moves.md, Lucky Chant; Lock-On).
Result<void> endOfTurn(BattleState &state, const Data &data, Turn &turn, const std::array<std::uint8_t, 4> &order) {
	// An ability that acts with a status gained this turn, as Shed Skin's draw here (battle.md, Abilities).
	for (std::uint8_t b = 0; b < state.count; ++b) {
		if (standing(state, b) && !abilityPlayed(state.battlers[b], state.count == kDoubleCount)) {
			return fail(std::format("battle: ability {} with a status is not played",
			                        state.battlers[b].ability));
		}
	}
	// Wish's heal, by place, before the weather's step (battle-moves.md, Wish): the battler there now heals; a
	// fainted one does not, and the wish ends.
	for (std::uint8_t b = 0; b < state.count; ++b) {
		if (state.wish[b] == 0 || --state.wish[b] != 0) {
			continue;
		}
		Battler &x = state.battlers[b];
		if (x.hp > 0) {
			turn.wished[b] = std::min<std::uint16_t>(std::max<std::uint16_t>(x.maxHp / kWishShare, 1), x.maxHp - x.hp);
			x.hp = static_cast<std::uint16_t>(x.hp + turn.wished[b]);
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
		// Speed Boost raises the holder's speed next, with no draw, below +6; not for one sent in during the
		// turn, whose turn of arrival is the next (battle.md, Abilities). One switched in at the turn's start
		// is not measured.
		if (x.ability == Ability::SpeedBoost && x.hp > 0) {
			if (state.turns != 0 && state.arrived[b] == state.turns) {
				return fail("battle: Speed Boost on the turn its holder switched in is not measured");
			}
			if (x.stages[Speed] < kMaxStage && state.arrived[b] != state.turns + 1) {
				++x.stages[Speed];
			}
		}
		// The held items' check comes after Aqua Ring, before the losses (battle-moves.md, Held items).
		turn.berried[b] = static_cast<std::uint16_t>(turn.berried[b] + heldHeal(state, b, data));
		if (auto r = sapped(state, b, data, turn); !r) {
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
			const auto loss = static_cast<std::uint16_t>(std::min<int>(std::max(x.maxHp / kCurseLossShare, 1), x.hp));
			if (loss == x.hp && state.count != kSides) {
				return fail(
					std::format("battle: battler {} fainting from a curse in a double battle is not measured", b));
			}
			x.hp = static_cast<std::uint16_t>(x.hp - loss);
			turn.cursed[b] = loss;
			if (auto r = knockedOut(state, b, data, turn); !r) {
				return r;
			}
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
	// Perish Song's count: its place among the steps is not measured, as nothing draws or faints there.
	if (auto r = perishStep(state, data, turn, order); !r) {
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
	for (std::uint8_t &left : state.mist) {  // after the screens, before Safeguard (battle-moves.md, Mist)
		if (left != 0) {
			--left;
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
	// Embargo's turns (battle-moves.md, Embargo): at 0 its bit goes.
	for (std::size_t b = 0; b < std::min<std::size_t>(state.count, std::size(state.battlers)); ++b) {
		Battler &x = state.battlers[b];
		if ((x.counters & kEmbargoTurns) != 0 && ((x.counters -= kEmbargoTurn) & kEmbargoTurns) == 0) {
			x.moveEffects &= ~kEmbargoed;
		}
	}
	return {};
}

// A multi battle's fallen foe or partner with members left, replaced at the turn's end from its own trainer's party,
// in battler order 1, 2, 3 (battle-doubles.md, Multi battles: a foe's replacement; the partner's replacement): one
// draw picks the opponent the AI scores against, the other when that one is down; then the single battle's pick of
// the next Pokémon; then the member comes in. Refused: hazards on its side.
Result<void> replaceFoes(BattleState &state, const Data &data) {
	struct Party {
		std::uint8_t battler;
		std::uint8_t BattleState::*count;
		std::array<Battler, 5> BattleState::*members;
		std::array<std::uint8_t, 5> BattleState::*places;
	};
	constexpr std::array<Party, 3> kFoes{{
		{1, &BattleState::reserves, &BattleState::reserve, &BattleState::reserveMember},
		{2, &BattleState::partnerReserves, &BattleState::partnerReserve, &BattleState::partnerReserveMember},
		{3, &BattleState::secondReserves, &BattleState::secondReserve, &BattleState::secondReserveMember},
	}};
	for (const Party &p : kFoes) {
		std::uint8_t &count = state.*p.count;
		std::array<Battler, 5> &members = state.*p.members;
		std::array<std::uint8_t, 5> &places = state.*p.places;
		if (standing(state, p.battler) || count == 0) {
			continue;
		}
		const std::uint8_t side = p.battler % kSides;
		if (state.rocks[side] || state.toxicSpikes[side] != 0) {
			return fail("battle: a multi battle's battler sent in onto hazards is not measured");
		}
		// The opponents are the other side's two battlers: an odd draw takes the lower-numbered (0 for a foe, 1 for
		// the partner), an even one the other.
		const auto first = static_cast<std::uint8_t>(1 - side);
		const auto second = static_cast<std::uint8_t>(first + 2);
		std::uint8_t opponent = (state.rng.next() & 1) != 0 ? first : second;
		if (!standing(state, opponent)) {
			opponent = opponent == first ? second : first;
		}
		auto picked = count == 1 ? Result<std::size_t>{0}
		                         : nextMember(std::span<const Battler>(members.data(), count), state.battlers[p.battler],
		                                      state.battlers[opponent], data);
		if (!picked) {
			return std::unexpected(picked.error());
		}
		const std::size_t at = *picked;
		enter(state, members[at], p.battler, data);
		// It counts as coming in on the next turn, as a player's member sent in after a faint (battle-doubles.md,
		// Multi battles: the partner's replacement).
		state.arrived[p.battler] = state.turns + 1;
		for (std::size_t i = at; i + 1 < count; ++i) {
			members[i] = members[i + 1];
			places[i] = places[i + 1];
		}
		count -= 1;
		members[count] = {};
		places[count] = 0;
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
	const auto order = sortBySpeed(state);
	// The end-of-turn effects come after the first sort: Future Sight's accuracy draw falls between the two
	// (battle-moves.md, Future Sight).
	if (auto r = endOfTurn(state, data, turn, order); !r) {
		return r;
	}
	// A multi battle's replacements come before the second sort (battle-doubles.md, Multi battles: the partner's
	// replacement).
	if (state.multi) {
		if (auto r = replaceFoes(state, data); !r) {
			return r;
		}
	}
	(void)sortBySpeed(state);
	// A single battle's faint here ends it, or its side sends a member in, with no closing pair (battle.md, A faint at
	// the turn's end).
	if (state.count == kSides && (!standing(state, 0) || !standing(state, 1))) {
		state.over = true;
		state.turns += 1;
		return {};
	}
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

}  // namespace pt::sim::battle
