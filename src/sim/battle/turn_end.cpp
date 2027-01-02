// Turns: the turn's end: weather, Uproar, rampages, Yawn, drains and the closing steps (battle.md, A whole
// turn).

#include "sim/battle/held_acts.h"
#include "sim/battle/turn_internal.h"
#include "sim/battle/ai.h"
#include "sim/battle/cures.h"

#include <algorithm>
#include <array>
#include <format>
#include <span>
#include <utility>

namespace pt::sim::battle {
// The weathers that cost HP at each turn's end, and who is spared: a battler of these types, or with this
// ability (battle-moves.md, Sandstorm; Rain Dance and Hail).
struct WeatherLoss {
	Weather weather;
	std::array<Type, 3> spared;
	Ability shelter;
	Turn::EndStep::Kind hurts;
};
constexpr std::array<WeatherLoss, 2> kWeatherLosses{{
	{Weather::Sand, {Type::Rock, Type::Ground, Type::Steel}, Ability::SandVeil,
	 Turn::EndStep::Kind::Sand},
	{Weather::Hail, {Type::Ice, Type::Ice, Type::Ice}, Ability::SnowCloak,
	 Turn::EndStep::Kind::Hail},
}};

// The weather's step at the turn's end, before every battler's (battle-moves.md, Sandstorm; Sunny Day; Rain
// Dance and Hail): its count falls, and at 0 it stops; else sand and hail take a sixteenth of the maximum HP,
// at least 1, from each battler standing that is not of a type spared and has neither the sheltering ability
// nor Magic Guard. A faint from it is refused. Sun and rain hurt nobody but Dry Skin's holders (weatherAbilities); the
// other abilities that work in a weather are refused while it is up.
// The abilities that act in a weather, by speed. Hydration in rain (battle.md, Shed Skin and Hydration).
// Dry Skin at the turn's end (battle.md, Abilities): in sun a standing holder not underground or under water loses an
// eighth of its maximum HP, at least 1; in rain a holder below its maximum heals an eighth, at least 1. A faint from
// it is refused.
constexpr int kDrySkinShare = 8;

using EndKind = Turn::EndStep::Kind;

// Tells the turn that `kind` changed battler `b`'s HP to what it is now.
void tell(Turn &turn, const BattleState &state, Turn::EndStep::Kind kind, std::uint8_t b) {
	turn.ends.push_back({.kind = kind, .battler = b, .hp = state.battlers[b].hp});
}

// What lasts some turns on a side runs out, first of all at the turn's end, a kind for both sides before the next
// (battle-moves.md, Reflect and Light Screen).
void sidesRunOut(BattleState &state, Turn &turn) {
	const auto falls = [&](std::uint8_t &left, std::uint8_t side, MoveId move) {
		if (left != 0 && --left == 0) {
			turn.ends.push_back({.kind = EndKind::Over, .battler = side, .move = raw(move)});
		}
	};
	for (const auto &[kind, move] : {std::pair{kReflect, MoveId::Reflect}, std::pair{kLightScreen, MoveId::LightScreen}}) {
		for (std::uint8_t side = 0; side < kSides; ++side) {
			falls(state.screens[side][kind], side, move);
		}
	}
	for (const auto &[lasting, move] : {std::pair{&BattleState::mist, MoveId::Mist}, std::pair{&BattleState::safeguard, MoveId::Safeguard},
	                                    std::pair{&BattleState::tailwind, MoveId::Tailwind}, std::pair{&BattleState::chant, MoveId::LuckyChant}}) {
		for (std::uint8_t side = 0; side < kSides; ++side) {
			falls((state.*lasting)[side], side, move);
		}
	}
}

Result<void> weatherAbilities(BattleState &state, Weather w, const Data &data, Turn &turn, std::span<const std::uint8_t> order) {
	for (const std::uint8_t b : order) {
		Battler &x = state.battlers[b];
		if (w == Weather::Rain) {
			cureByAbility(state, b, Ability::Hydration, turn);
		}
		if (x.ability != Ability::DrySkin || x.hp == 0) {
			continue;
		}
		const auto share = static_cast<std::uint16_t>(std::max(x.maxHp / kDrySkinShare, 1));
		if (w == Weather::Sun && (x.moveEffects & (kUnderground | kUnderwater)) == 0) {
			if (share >= x.hp) {
				if (auto r = unmeasured(data,
				    std::format("battle: battler {} fainting to Dry Skin in sun is not measured", b)); !r) {
					return r;
				}
			}
			turn.sanded[b] = std::min(share, x.hp);
			x.hp = static_cast<std::uint16_t>(x.hp - turn.sanded[b]);
			tell(turn, state, EndKind::DryLoss, b);
			if (auto r = knockedOut(state, b, data, turn); !r) {
				return r;
			}
		} else if (w == Weather::Rain && x.hp < x.maxHp) {
			x.hp = static_cast<std::uint16_t>(std::min<int>(x.hp + share, x.maxHp));
			tell(turn, state, EndKind::DryGain, b);
		}
	}
	return {};
}

Result<void> weatherStep(BattleState &state, const Data &data, Turn &turn, std::span<const std::uint8_t> order) {
	for (std::uint8_t b = 0; b < state.count; ++b) {
		const std::uint8_t ability = state.battlers[b].ability;
		if (weatherRefused(state.weather, ability, state.count == kDoubleCount)) {
			if (auto r = unmeasured(data, std::format("battle: ability {} in weather {} is not measured",
			    state.battlers[b].ability, static_cast<int>(state.weather))); !r) {
				return r;
			}
		}
	}
	if (state.weatherLeft == 0) {
		return {};
	}
	if (state.weatherLeft != kWeatherEndless && --state.weatherLeft == 0) {
		turn.ends.push_back({.kind = EndKind::WeatherOff, .weather = std::to_underlying(state.weather)});
		state.weather = Weather::None;
		return {};
	}
	const Weather w = weatherAt(state);
	if (w != Weather::None) {
		turn.ends.push_back({.kind = EndKind::WeatherOn, .weather = std::to_underlying(w)});
	}
	const auto *loss = std::ranges::find(kWeatherLosses, w, &WeatherLoss::weather);
	if (loss == kWeatherLosses.end()) {
		return weatherAbilities(state, w, data, turn, order);
	}
	for (const std::uint8_t b : order) {
		Battler &x = state.battlers[b];
		const bool spared = std::ranges::any_of(x.types, [&](std::uint8_t t) {
			return std::ranges::any_of(loss->spared, [t](Type s) { return t == raw(s); });
		});
		if (x.hp == 0 || spared || x.ability == loss->shelter || x.ability == Ability::MagicGuard) {
			continue;
		}
		const auto lost = static_cast<std::uint16_t>(std::max(x.maxHp / kSandShare, 1));
		turn.sanded[b] = std::min(lost, x.hp);
		x.hp = static_cast<std::uint16_t>(x.hp - turn.sanded[b]);
		tell(turn, state, loss->hurts, b);
		if (auto r = knockedOut(state, b, data, turn); !r) {
			return r;
		}
	}
	return {};
}

// Uproar's step at the turn's end (battle-moves-3.md, Uproar): it wakes who sleeps, and its turns fall by 1. At 0, or if its
// user was kept from moving but by sleep, it ends.
void uproarStep(BattleState &state, Turn &turn) {
	for (std::uint8_t b = 0; b < state.count; ++b) {
		Battler &x = state.battlers[b];
		if ((x.condition & kUproarTurns) == 0) {
			continue;
		}
		for (std::uint8_t i = 0; i < state.count; ++i) {
			Battler &y = state.battlers[i];
			if (y.hp != 0 && (y.status & kSleepTurns) != 0 && keptAwake(state, y)) {
				y.status &= ~kSleepTurns;
				tell(turn, state, EndKind::Roused, i);
			}
		}
		x.condition -= kUproarTurn;
		if (!turn.slept[b] && std::ranges::none_of(turn.actions, [b](const Action &a) { return a.battler == b; })) {
			x.condition &= ~kUproarTurns;
		}
		turn.ends.push_back({.kind = EndKind::Uproar, .battler = b, .hp = x.hp,
							 .count = static_cast<std::uint8_t>((x.condition & kUproarTurns) >> kUproarShift)});
	}
}

// Petal Dance's step at the turn's end (battle-moves.md, Petal Dance): its turns fall by 1. Kept from
// moving this turn, the lock ends there; at 0 a battler not confused, without Own Tempo, is confused for a
// draw % 4 + 2 turns. One asleep at the turn's end, and two in its turns at once (the game goes in speed
// order), are refused.
Result<void> rampageStep(BattleState &state, const Data &data, const Turn &turn) {
	const auto rampaging = [](const Battler &y) { return (y.condition & kRampageTurns) != 0; };
	if (std::ranges::count_if(std::span(state.battlers).first(state.count), rampaging) > 1) {
		if (auto r = unmeasured(data, "battle: two battlers in Petal Dance's turns at once are not measured"); !r) {
			return r;
		}
	}
	for (std::uint8_t b = 0; b < state.count; ++b) {
		Battler &x = state.battlers[b];
		if ((x.condition & kRampageTurns) == 0) {
			continue;
		}
		if ((x.status & kSleepTurns) != 0) {
			if (auto r = unmeasured(data,
			    std::format("battle: battler {} asleep in Petal Dance's turns is not measured", b)); !r) {
				return r;
			}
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
// asleep, one draw for its turns, 2 to 5, but for one Insomnia or Vital Spirit keeps awake. Two falling asleep at one end, or one in Bounce or Dig, are refused.
Result<void> drowsyStep(BattleState &state, const Data &data, Turn &turn) {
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
		if (x.ability == Ability::Insomnia || x.ability == Ability::VitalSpirit ||
		    (x.ability == Ability::LeafGuard && weatherAt(state) == Weather::Sun)) {
			tell(turn, state, EndKind::StaysAwake, b);
			continue;
		}
		if (keptAwake(state, x)) {
			tell(turn, state, (x.condition & kUproarTurns) != 0 ? EndKind::Sleepless : EndKind::KeptUp, b);
			continue;
		}
		if (++asleep > 1) {
			if (auto r = unmeasured(data, std::format("battle: battler {} falling asleep from Yawn beside another is not measured", b)); !r) {
				return r;
			}
		}
		if (airborne(x, data) || underground(x, data) || underwater(x, data) || vanished(x, data)) {
			comeBack(x);  // sleep ends its hiding at once (battle-moves-2.md, Fly)
		}
		x.status = state.rng.next() % kLengthSpan + kSleepShortest;
		tell(turn, state, EndKind::Dozes, b);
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
		if (auto r = unmeasured(data,
		    "battle: both battlers fainting from Perish Song in a trainer battle or with the player's last "
		    "member is not measured"); !r) {
			return r;
		}
	}
	for (std::size_t i = 0; i < last; ++i) {
		const std::uint8_t b = order[i];
		if (b >= state.perish.size() || (state.battlers[b].moveEffects & kPerishing) == 0 ||
		    state.battlers[b].hp == 0) {
			continue;
		}
		Battler &x = state.battlers[b];
		if (state.perish[b] == 0) {
			x.moveEffects &= ~kPerishing;
			x.hp = 0;
		}
		tell(turn, state, EndKind::Perish, b);
		turn.ends.back().count = state.perish[b];
		if (state.perish[b] != 0) {
			--state.perish[b];
			continue;
		}
		if (state.count == kSides && b == 1 && state.reserves > 0) {
			if (auto r = unmeasured(data,
			    "battle: a trainer's Pokémon fainting from Perish Song with a member left is not measured"); !r) {
				return r;
			}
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
	const bool oozes = x.ability == Ability::LiquidOoze;
	const auto loss = static_cast<std::uint16_t>(std::min<int>(std::max(x.maxHp / kSeedShare, 1), x.hp));
	if (loss == x.hp && state.count != kSides) {
		if (auto r = unmeasured(data,
		    std::format("battle: battler {} fainting from Leech Seed in a double battle is not measured", b)); !r) {
			return r;
		}
	}
	x.hp = static_cast<std::uint16_t>(x.hp - loss);
	turn.sapped[b] = loss;
	const std::uint32_t fed = rootedHeal(heldBy(gainer, data.holds), loss);
	const bool blocked = (gainer.moveEffects & kHealBlocked) != 0;  // battle-moves-2.md, Heal Block
	if (!oozes) {
		gainer.hp = static_cast<std::uint16_t>(std::min<std::uint32_t>(gainer.hp + (blocked ? 0u : fed), gainer.maxHp));
	} else if (gainer.ability != Ability::MagicGuard) {  // battle.md, Liquid Ooze
		gainer.hp = static_cast<std::uint16_t>(gainer.hp - std::min<std::uint32_t>(gainer.hp, fed));
	}
	turn.ends.push_back({.kind = EndKind::Seed, .battler = b, .hp = x.hp, .gainer = seeder, .gainerHp = gainer.hp, .oozed = oozes});
	if (auto r = knockedOut(state, b, data, turn); !r) {
		return r;
	}
	return knockedOut(state, seeder, data, turn);
}

// A single battle's fallen foe gives its experience at once, before the steps still to come (battle.md, The order at the
// turn's end).
Result<void> giveGains(BattleState &state, Turn &turn) {
	if (turn.foeFell) {
		if (auto r = turn.foeFell(state, turn); !r) {
			return r;
		}
	}
	turn.ends.push_back({.kind = EndKind::Gains, .hp = state.battlers[0].hp, .maxHp = state.battlers[0].maxHp});
	return {};
}

// Poison and burn, then a hold, at the turn's end, with no draw (battle.md, Burn and poison; battle-moves.md,
// Wrap and Bind), and the Future Sight's landing (its place in the order is a guess), and the lasting
// effects' turns (battle-moves.md, Lucky Chant; Lock-On).
Result<void> endOfTurn(BattleState &state, const Data &data, Turn &turn, const std::array<std::uint8_t, 4> &order) {
	const std::span<const std::uint8_t> bySpeed(order.data(), state.count);
	// A double battle ends as its first side is out (battle-doubles.md, A side out at the turn's end).
	const auto ended = [&] {
		return state.count == kSides ? !(standing(state, 0) && standing(state, 1)) && battleEnds(state) : sideOut(state);
	};
	sidesRunOut(state, turn);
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
			tell(turn, state, EndKind::Wish, b);
		}
	}
	const bool foeUp = state.count == kSides && standing(state, 1);
	if (auto r = weatherStep(state, data, turn, bySpeed); !r) {
		return r;
	}
	if (ended()) {
		return {};  // by the weather, which has hurt both
	}
	auto foeFell = [&, up = foeUp]() mutable -> Result<void> {
		if (!up || standing(state, 1)) {
			return {};
		}
		up = false;
		return giveGains(state, turn);
	};
	if (auto r = foeFell(); !r) {
		return r;
	}
	// Each battler runs its steps before the next one's (battle.md, The turn's end).
	for (const std::uint8_t b : bySpeed) {
		Battler &x = state.battlers[b];
		// Aqua Ring heals before the losses (battle-moves.md, Aqua Ring).
		const bool blocked = (x.moveEffects & kHealBlocked) != 0;  // battle-moves-2.md, Heal Block
		if ((x.moveEffects & kAquaRing) != 0 && x.hp > 0 && !blocked) {
			turn.ringed[b] = std::min<std::uint16_t>(std::max<std::uint16_t>(x.maxHp / kAquaRingShare, 1), x.maxHp - x.hp);
			x.hp = static_cast<std::uint16_t>(x.hp + turn.ringed[b]);
			if (turn.ringed[b] > 0) {
				tell(turn, state, EndKind::Ring, b);
			}
		}
		// Ingrain's roots heal next, with no draw (battle-moves.md, Ingrain).
		if ((x.moveEffects & kRooted) != 0 && x.hp > 0 && !blocked) {
			const auto rooted =
				static_cast<std::uint16_t>(std::min<std::uint32_t>(rootedHeal(heldBy(x, data.holds), std::max<std::uint32_t>(x.maxHp / kIngrainShare, 1)), x.maxHp - x.hp));
			turn.ringed[b] = static_cast<std::uint16_t>(turn.ringed[b] + rooted);
			x.hp = static_cast<std::uint16_t>(x.hp + rooted);
			if (rooted > 0) {
				tell(turn, state, EndKind::Roots, b);
			}
		}
		// Speed Boost raises the holder's speed next, with no draw, below +6; not for one sent in during the
		// turn, by a switch too: its first turn is the next (battle.md, Rough Skin and Speed Boost).
		if (x.ability == Ability::SpeedBoost && x.hp > 0) {
			// The trainer's reserve that comes in for its action has the next turn in `arrived` already (swapIn).
			const std::uint32_t first = state.arrived[b] + (state.cameInTurn[b] ? 1u : 0u);
			if (x.stages[Speed] < kMaxStage && first <= state.turns) {
				++x.stages[Speed];
			}
		}
		cureByAbility(state, b, Ability::ShedSkin, turn);
		// The held items' check comes after Aqua Ring, before the losses (battle-moves.md, Held items).
		if (const std::uint16_t healed = heldHeal(state, b, data); healed > 0) {
			turn.berried[b] = static_cast<std::uint16_t>(turn.berried[b] + healed);
			tell(turn, state, EndKind::Berry, b);
		}
		if (const auto note = heldCheck(state, b, data)) {
			tellEnd(turn, state, *note);
		}
		if (auto r = leftovers(state, b, data, turn); !r) {
			return r;
		}
		if (auto r = sapped(state, b, data, turn); !r) {
			return r;
		}
		const std::uint16_t lost = residual(x);
		turn.residual[b] = std::min(lost, x.hp);
		x.hp = static_cast<std::uint16_t>(x.hp - turn.residual[b]);
		if (turn.residual[b] > 0) {
			tell(turn, state, (x.status & kBurned) != 0 ? EndKind::Burn : EndKind::Poison, b);
			if (auto r = knockedOut(state, b, data, turn); !r) {
				return r;
			}
		}
		// A curse's loss comes after poison and a burn (battle-moves.md, Curse).
		if ((x.condition & kCursed) != 0 && x.hp > 0 && x.ability != Ability::MagicGuard) {
			const auto loss = static_cast<std::uint16_t>(std::min<int>(std::max(x.maxHp / kCurseLossShare, 1), x.hp));
			if (loss == x.hp && state.count != kSides) {
				if (auto r = unmeasured(data,
				    std::format("battle: battler {} fainting from a curse in a double battle is not measured",
				                b)); !r) {
					return r;
				}
			}
			x.hp = static_cast<std::uint16_t>(x.hp - loss);
			turn.cursed[b] = loss;
			tell(turn, state, EndKind::Curse, b);
			if (auto r = knockedOut(state, b, data, turn); !r) {
				return r;
			}
		}
		const bool held = (x.condition & kTrapTurns) != 0 && x.hp > 0;
		const std::uint16_t holding = held ? state.trapMove[b] : std::uint16_t{0};
		auto squeezed = squeeze(x);
		if (!squeezed) {
			return std::unexpected(squeezed.error());
		}
		if (*squeezed >= x.hp && *squeezed > 0) {
			if (auto r = unmeasured(data,
			                         std::format("battle: battler {} fainting from a hold is not measured", b)); !r) {
				return r;
			}
		}
		turn.squeezed[b] = std::min(*squeezed, x.hp);
		x.hp = static_cast<std::uint16_t>(x.hp - turn.squeezed[b]);
		if (held) {
			tell(turn, state, (x.condition & kTrapTurns) != 0 ? EndKind::Hold : EndKind::LetGo, b);
			turn.ends.back().move = holding;
		}
		if (turn.squeezed[b] > 0) {
			if (auto r = knockedOut(state, b, data, turn); !r) {
				return r;
			}
		}
		if ((x.condition & kTrapTurns) == 0) {
			state.trapper[b] = kNoBattler;
		}
		if (auto r = orbs(state, b, data, turn); !r) {
			return r;
		}
		if (ended()) {
			return {};  // the battle is over: the slower one's steps do not come
		}
		if (auto r = foeFell(); !r) {
			return r;
		}
	}
	// Petal Dance's step comes after the losses and before Yawn's (battle-moves.md, Petal Dance).
	if (auto r = rampageStep(state, data, turn); !r) {
		return r;
	}
	// Yawn's sleep comes after the losses and before Future Sight's landing (battle-moves.md, Yawn).
	if (auto r = drowsyStep(state, data, turn); !r) {
		return r;
	}
	// Perish Song's count: its place among the steps is not measured, as nothing draws or faints there.
	if (auto r = perishStep(state, data, turn, order); !r) {
		return r;
	}
	const std::array<bool, 4> stood{standing(state, 0), standing(state, 1), standing(state, 2), standing(state, 3)};
	if (ended()) {
		return {};  // the battle is over: no landing (battle-moves.md, Future Sight)
	}
	if (auto r = foreseenLanding(state, data, turn); !r) {
		return r;
	}
	for (std::uint8_t b = 0; b < state.count; ++b) {
		if (stood[b] && !standing(state, b)) {
			if (auto r = knockedOut(state, b, data, turn); !r) {
				return r;
			}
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
	if (state.gravity != 0 && --state.gravity == 0) {  // battle-moves.md, Gravity
		turn.ends.push_back({.kind = EndKind::Over, .move = raw(MoveId::Gravity)});
	}
	uproarStep(state, turn);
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
	// Heal Block's turns (battle-moves-2.md, Heal Block): at 0 its bit goes.
	for (std::uint8_t b = 0; b < state.count; ++b) {
		Battler &x = state.battlers[b];
		if (x.hp > 0 && (x.counters & kHealBlockTurns) != 0 && ((x.counters -= kHealBlockTurn) & kHealBlockTurns) == 0) {
			x.moveEffects &= ~kHealBlocked;
			tell(turn, state, EndKind::HealBlockOver, b);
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

// A fallen foe of two trainers, or a multi battle's partner, with members left, replaced at the turn's end from its
// own trainer's party,
// in battler order 1, 2, 3 (battle-doubles.md, Multi battles: a foe's replacement; the partner's replacement): one
// draw picks the opponent the AI scores against, the other when that one is down; then the single battle's pick of
// the next Pokémon; then the member comes in. Refused: hazards on its side.
Result<void> replaceFoes(BattleState &state, const Data &data) {
	for (const std::uint8_t battler : {std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{3}}) {
		if (battler == 2 && !state.multi) {
			continue;  // the player's own
		}
		Bench bench = benchOf(state, battler);
		if (standing(state, battler) || bench.count == 0) {
			continue;
		}
		const std::uint8_t side = battler % kSides;
		if (state.rocks[side] || state.toxicSpikes[side] != 0 || state.spikes[side] != 0) {
			if (auto r = unmeasured(data,
			                         "battle: a multi battle's battler sent in onto hazards is not measured"); !r) {
				return r;
			}
		}
		// The opponents are the other side's two battlers: an odd draw takes the lower-numbered (0 for a foe, 1 for
		// the partner), an even one the other.
		const auto first = static_cast<std::uint8_t>(1 - side);
		const auto second = static_cast<std::uint8_t>(first + 2);
		std::uint8_t opponent = (state.rng.next() & 1) != 0 ? first : second;
		if (!standing(state, opponent)) {
			opponent = opponent == first ? second : first;
		}
		auto picked = bench.count == 1 ? Result<std::size_t>{0}
		                         : nextMember(std::span<const Battler>(bench.member.data(), bench.count), state.battlers[battler],
		                                      state.battlers[opponent], data);
		if (!picked && !past(data, picked.error())) {
			return std::unexpected(picked.error());
		}
		const std::size_t at = picked.value_or(0);
		enter(state, bench.member[at], battler, data);
		// It counts as coming in on the next turn, as a player's member sent in after a faint (battle-doubles.md,
		// Multi battles: the partner's replacement).
		state.arrived[battler] = state.turns + 1;
		bench.out = bench.place[at];
		for (std::size_t i = at; i + 1 < bench.count; ++i) {
			bench.member[i] = bench.member[i + 1];
			bench.place[i] = bench.place[i + 1];
		}
		bench.count -= 1;
		bench.member[bench.count] = {};
		bench.place[bench.count] = 0;
	}
	return {};
}

// The moves of a turn (battle.md, Turn order; battle-doubles.md, Double battles: a whole turn): the order by
// priority and speed, the opening draws, each battler's move after a sort by speed, the end of the turn, and
// its closing draws: two sorts, a pass, a sort. A single battle ends at a faint (battle.md, Fainting); a
// double one waits for the player's member when one of its battlers is down with one left (battle-doubles.md,
// Double battles: a replacement).
// Whether a double battle's side has nobody left to fight.
bool sideOut(const BattleState &state) {
	// A multi battle is lost when the player's own battler is down with no member left, the partner's standing or
	// not (battle-doubles.md, Multi battles).
	const bool player = !standing(state, 0) && (state.multi || !standing(state, 2)) && state.playerReserves == 0;
	// The foes are out when both are down with no member left (battle-doubles.md, Multi battles: a foe's
	// replacement).
	const bool foes = !standing(state, 1) && !standing(state, 3) &&
	                  (!twoFoes(state) || (state.reserves == 0 && state.secondReserves == 0));
	return player || foes;
}

// Whether each battler that stood in `stood` and is down now fell to a loss measured to end a double battle
// (battle-doubles.md, A side out at the turn's end).
bool fellMeasured(const BattleState &state, const Turn &turn, const std::array<bool, 4> &stood) {
	constexpr std::array kMeasured{EndKind::Poison, EndKind::Burn, EndKind::Sand, EndKind::Hail, EndKind::Perish};
	for (std::uint8_t b = 0; b < state.count; ++b) {
		if (stood[b] && !standing(state, b) && std::ranges::none_of(turn.ends, [&](const Turn::EndStep &step) {
			    return step.battler == b && step.hp == 0 && std::ranges::contains(kMeasured, step.kind);
		    })) {
			return false;
		}
	}
	return true;
}

// The turn's end by `ends`, and with playing on by less of the data (play_on.h).
Result<void> endsPlayed(BattleState &state, const Data &data, Turn &turn, const Part &ends) {
	// what lasts by an effect that is not played ends with it; poison, burns and the like go on
	const auto freed = [&state] {
		for (Battler &b : state.battlers) {
			b.condition &= kConfusionTurns | kInfatuation;
			b.moveEffects = 0;
		}
		state.foreseen = {};
		state.foreseeing = {};
	};
	return orLess(state, turn, data, ends, freed, [] {});
}

// The end of a single battle's turn that a faint cut short. Where the fallen side has a member to send in, the turn's
// end still comes for the battler left standing, after the pass of the last action and the experience a fallen foe gives;
// nothing draws after it (battle.md, Fainting).
Result<void> closeFallen(BattleState &state, const Data &data, Turn &turn) {
	if (battleEnds(state)) {
		state.turns += 1;
		return {};
	}
	passFallen(state);
	const std::array<std::uint8_t, 4> order{0, 1, 2, 3};  // one stands, so none comes before another
	const auto ends = [&](const Data &by) -> Result<void> {
		const bool given = std::ranges::any_of(turn.ends, [](const auto &e) { return e.kind == EndKind::Gains; });
		if (!standing(state, 1) && !given) {  // one that fell to the rocks gave them as it came in
			if (auto r = giveGains(state, turn); !r) {
				return r;
			}
		}
		return endOfTurn(state, by, turn, order);
	};
	if (auto r = endsPlayed(state, data, turn, ends); !r) {
		return r;
	}
	state.turns += 1;
	return {};
}

// The turn's end after every battler acted: end-of-turn effects, the sorts the game makes, and a replacement wait.
Result<void> closeTurn(BattleState &state, const Data &data, Turn &turn) {
	eatCures(state, data, turn);
	const std::array<bool, 4> stood{standing(state, 0), standing(state, 1), standing(state, 2), standing(state, 3)};
	const auto order = sortBySpeed(state, data.holds);
	// The end-of-turn effects come after the first sort: Future Sight's accuracy draw falls between the two
	// (battle-moves.md, Future Sight).
	const auto ends = [&](const Data &by) { return endOfTurn(state, by, turn, order); };
	if (auto r = endsPlayed(state, data, turn, ends); !r) {
		return r;
	}
	// A double battle's side out ends it at once: no member comes in and nothing more draws (battle-doubles.md, A side
	// out at the turn's end).
	if (state.count != kSides && sideOut(state)) {
		if (!fellMeasured(state, turn, stood)) {
			if (auto r = unmeasured(data, "battle: a double battle's side out at the turn's end by this loss is not "
			                              "measured"); !r) {
				return r;
			}
		}
		state.over = true;
		state.turns += 1;
		return {};
	}
	// A multi battle's replacements come before the second sort (battle-doubles.md, Multi battles: the partner's
	// replacement).
	if (twoFoes(state)) {
		if (auto r = replaceFoes(state, data); !r) {
			return r;
		}
	}
	// The player's member comes in before the second sort: `replace` makes that sort (battle-doubles.md, A replacement).
	const bool waits = state.count == kDoubleCount && state.playerReserves > 0 &&
	                   (!standing(state, 0) || (!state.multi && !standing(state, 2)));
	if (!waits) {
		(void)sortBySpeed(state, data.holds);
	}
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
			state.turns += 1;
			return {};
		}
	}
	arrivalPass(state, data);
	(void)sortBySpeed(state, data.holds);
	state.turns += 1;
	return {};
}

void stepEnds(BattleState &state, Turn &turn) {
	for (Battler &b : state.battlers) {
		b.called = heldByCalled(b) ? b.called : std::uint16_t{0};
	}
	turn.foeFell = {};
	for (std::size_t b = 0; b < state.battlers.size(); ++b) {
		if (const auto kept = std::exchange(state.roosted[b], std::nullopt)) {
			state.battlers[b].types = *kept;
		}
	}
}

}  // namespace pt::sim::battle
