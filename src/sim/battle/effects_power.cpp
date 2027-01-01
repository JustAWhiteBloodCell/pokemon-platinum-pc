// Move effects: the moves whose power varies (battle-moves.md).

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

// Gyro Ball's power at `target` (battle-moves.md, Gyro Ball), from the speeds the last compare stored. A
// speed changed since that compare is refused: whether the game compares again first is not measured.
Result<std::uint16_t> gyroBallPower(const Context &c, const Move &, std::uint8_t target) {
	const BattleState &s = c.state;
	const std::uint8_t who = c.who;
	for (std::uint8_t b : {who, target}) {
		if (s.compared[b] != turnSpeed(s, b, c.data.holds)) {
			return fail(std::format("battle: Gyro Ball with battler {}'s speed changed since the last compare is not "
			                        "measured", b));
		}
	}
	return gyroPower(s.compared[who], s.compared[target]);
}

// Wake-Up Slap's power: doubled at a sleeping target (battle-moves.md, Wake-Up Slap).
Result<std::uint16_t> slapPower(const Context &c, const Move &m, std::uint8_t target) {
	const bool asleep = (c.state.battlers[target].status & kSleepTurns) != 0;
	return static_cast<std::uint16_t>(asleep ? m.power * kSlapTenths / kTenths : m.power);
}

// Low Kick and Grass Knot's power: by the target's weight (battle-moves.md, Low Kick and Grass Knot).
Result<std::uint16_t> weightPower(const Context &c, const Move &, std::uint8_t target) {
	const std::uint16_t species = c.state.battlers[target].species;
	if (species >= c.data.weights.size()) {
		return fail(std::format("battle: no weight for species {}", species));
	}
	return powerByWeight(c.data.weights[species]);
}

// Revenge and Avalanche's power: doubled when the target dealt the user damage earlier this turn; a status move, a
// miss and a partner aimed at elsewhere do not count (battle-moves.md, Revenge and Avalanche).
Result<std::uint16_t> revengePower(const Context &c, const Move &m, std::uint8_t target) {
	const bool struck = std::ranges::any_of(c.turn.actions, [&](const Action &a) {
		return a.battler == target && a.target == c.who && a.damage > 0;
	});
	return static_cast<std::uint16_t>(struck ? m.power * kRevengeTenths / kTenths : m.power);
}

// Payback's power: doubled at a target that has had its turn's action already (battle-moves.md, Payback).
Result<std::uint16_t> paybackPower(const Context &c, const Move &m, std::uint8_t target) {
	const bool acted = c.turn.pending[target] == 0;
	return static_cast<std::uint16_t>(acted ? m.power * kPaybackTenths / kTenths : m.power);
}

// Wring Out's power: 1 + 120 x HP / maximum HP of the target, before the accuracy draw (battle-moves.md,
// Wring Out).
Result<std::uint16_t> wringPower(const Context &c, const Move &, std::uint8_t target) {
	const Battler &b = c.state.battlers[target];
	if (b.maxHp == 0) {
		return fail("battle: Wring Out at a target with no maximum HP");
	}
	return static_cast<std::uint16_t>(1 + kWringSpan * b.hp / b.maxHp);
}

// Brine's power: doubled at a target at half its maximum HP or less (battle-moves.md, Brine).
Result<std::uint16_t> brinePower(const Context &c, const Move &m, std::uint8_t target) {
	const Battler &b = c.state.battlers[target];
	const bool low = b.hp <= b.maxHp / 2;
	return static_cast<std::uint16_t>(low ? m.power * kBrineTenths / kTenths : m.power);
}

// Facade's power: doubled with its user poisoned, burned or paralysed (battle-moves-2.md, Facade).
Result<std::uint16_t> facadePower(const Context &c, const Move &m, std::uint8_t) {
	const bool ill = (c.state.battlers[c.who].status & kFacadeStatuses) != 0;
	return static_cast<std::uint16_t>(ill ? 2 * m.power : m.power);
}

// Surf's and Whirlpool's power: doubled at a battler under water (battle-moves-2.md, Dive).
Result<std::uint16_t> surfPower(const Context &c, const Move &m, std::uint8_t target) {
	const bool down = underwater(c.state.battlers[target], c.data);
	return static_cast<std::uint16_t>(down ? m.power * kAloftTenths / kTenths : m.power);
}

// Assurance's power: doubled at a target that has lost HP this turn, healed since or not (battle-moves.md, Assurance).
Result<std::uint16_t> assurancePower(const Context &c, const Move &m, std::uint8_t target) {
	const bool struck = std::ranges::any_of(c.turn.actions, [&](const Action &a) {
		return a.target == target && a.battler != target && a.damage > 0 && a.decoy == Decoy::None;
	});
	const bool hurt = struck || c.state.battlers[target].hp < c.turn.opened[target];
	return static_cast<std::uint16_t>(hurt ? m.power * kAssuranceTenths / kTenths : m.power);
}

// Gust's and Twister's power: doubled at a battler in the air (battle-moves.md, Bounce).
Result<std::uint16_t> aloftPower(const Context &c, const Move &m, std::uint8_t target) {
	const bool up = airborne(c.state.battlers[target], c.data);
	return static_cast<std::uint16_t>(up ? m.power * kAloftTenths / kTenths : m.power);
}

// Earthquake's power: doubled at a battler underground (battle-moves.md, Dig).
Result<std::uint16_t> undergroundPower(const Context &c, const Move &m, std::uint8_t target) {
	const bool down = underground(c.state.battlers[target], c.data);
	return static_cast<std::uint16_t>(down ? m.power * kAloftTenths / kTenths : m.power);
}

// Fury Cutter's power: doubled for each hit in a row before it (battle-moves-2.md, Fury Cutter).
Result<std::uint16_t> furyPower(const Context &c, const Move &m, std::uint8_t) {
	return static_cast<std::uint16_t>(m.power << c.state.furyCuts[c.who]);
}

// Flail and Reversal's power from the user's HP at its use (battle-moves.md, Flail and Reversal).
Result<std::uint16_t> flailPower(const Context &c, const Move &, std::uint8_t) {
	const Battler &self = c.state.battlers[c.who];
	if (self.maxHp == 0) {
		return fail("battle: Flail by a battler with no maximum HP");
	}
	const std::uint32_t share = std::max<std::uint32_t>(self.hp * kFlailScale / self.maxHp, self.hp > 0 ? 1 : 0);
	const auto *band = std::ranges::find_if(kFlailBands, [&](const auto &b) { return share <= b.first; });
	return band == kFlailBands.end() ? kFlailBands.back().second : band->second;
}

// Return's and Frustration's power (battle-moves.md, Frustration and Return).
Result<std::uint16_t> friendshipPower(const Context &c, const Move &m, std::uint8_t) {
	return friendPower(c.state.battlers[c.who], m);
}

// Eruption's and Water Spout's power: the move's times the user's HP over its maximum, rounded down, at least 1
// (battle-moves.md, Eruption and Water Spout).
Result<std::uint16_t> spoutPower(const Context &c, const Move &m, std::uint8_t) {
	const Battler &self = c.state.battlers[c.who];
	if (self.maxHp == 0) {
		return fail("battle: Water Spout by a battler with no maximum HP");
	}
	return static_cast<std::uint16_t>(std::max<std::uint32_t>(1, std::uint32_t{m.power} * self.hp / self.maxHp));
}

// Punishment's power: 60 and 20 more for each stage the target's eight stages are raised in all, at most 200
// (battle-moves.md, Punishment).
constexpr std::uint16_t kPunishBase = 60, kPunishStep = 20, kPunishMost = 200;
Result<std::uint16_t> punishmentPower(const Context &c, const Move &, std::uint8_t target) {
	const std::uint32_t raised = raisedStages(c.state.battlers[target]);
	return static_cast<std::uint16_t>(std::min<std::uint32_t>(kPunishBase + kPunishStep * raised, kPunishMost));
}

// The moves whose power is worked out at their use.
using PowerHook = Result<std::uint16_t> (*)(const Context &, const Move &, std::uint8_t target);
constexpr std::array<std::pair<Effect, PowerHook>, 20> kPowerHooks{{
	{Effect::Surf, surfPower},
	{Effect::Spout, spoutPower},
	{Effect::Punishment, punishmentPower},
	{Effect::Gust, aloftPower},
	{Effect::Twister, aloftPower},
	{Effect::Earthquake, undergroundPower},
	{Effect::Whirlpool, surfPower},
	{Effect::FuryCutter, furyPower},
	{Effect::Payback, paybackPower},
	{Effect::Assurance, assurancePower},
	{Effect::Brine, brinePower},
	{Effect::Facade, facadePower},
	{Effect::WringOut, wringPower},
	{Effect::Return, friendshipPower},
	{Effect::Frustration, friendshipPower},
	{Effect::Flail, flailPower},
	{Effect::GyroBall, gyroBallPower},
	{Effect::Revenge, revengePower},
	{Effect::WakeUpSlap, slapPower},
	{Effect::WeightPower, weightPower},
}};

// The move as it strikes `target`: its record, with the power a hook works out.
Result<Move> poweredAt(const Context &c, std::uint8_t target) {
	Move m = c.move;
	if (m.effect == Effect::Stomp && (c.state.battlers[target].moveEffects & kMinimized) != 0) {
		return fail("battle: Stomp at a battler that used Minimize is not measured");
	}
	for (const auto &[effect, hook] : kPowerHooks) {
		if (m.effect == effect) {
			auto power = hook(c, m, target);
			if (!power) {
				return std::unexpected(power.error());
			}
			m.power = *power;
		}
	}
	// After the power is chosen (battle-moves.md, Helping Hand).
	if (c.turn.helped[c.who]) {
		m.power = static_cast<std::uint16_t>(m.power * kHelpedTenths / kTenths);
	}
	return m;
}

}  // namespace pt::sim::battle
