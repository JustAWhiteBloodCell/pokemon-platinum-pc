// Trainer AI: the AI's damage estimates and the moves it counts as damaging (battle.md, flags).

#include "sim/battle/ai_internal.h"

#include <algorithm>
#include <array>
#include <format>
#include <span>
#include <vector>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

}  // namespace

// The trainer AI's damage estimate for flags 1 and 7: no critical hit, the highest random factor (battle.md, flags).
// The target side's screens cut it as in the battle (battle-moves.md, Reflect and Light Screen), and in a
// double battle a move at more than one battler takes the spread 3/4 (battle-moves.md, Earthquake). The
// weather counts as in the battle (battle-moves-2.md, Flower Gift).
Result<std::uint16_t> estimate(const Battler &attacker, const Battler &defender, const Move &m, const Data &data,
                               const Screens &screens, Weather weather, bool doubles) {
	const bool spread = doubles && (m.target == Target::BothFoes || m.target == Target::AllOthers);
	const Screened screened = m.kind == MoveKind::Physical ? screens[kReflect]
	                          : m.kind == MoveKind::Special ? screens[kLightScreen]
	                                                        : Screened::None;
	Holds holds = holdsOf(attacker, defender, data.holds);
	if (holds.user.effect == HoldEffect::LifeOrb) {
		holds.user = {};  // the estimate leaves it out (battle-moves.md, Held items)
	}
	return damage(strikingIn(weather, attacker), bracedIn(weather, attacker, defender), m, data.types, false, kRandomTop,
	              spread, screened, weather,
	              gendersOf(attacker, defender, data), holds);
}

// Future Sight, a damaging move the AI estimates as one landing now (battle-moves.md, Future Sight).
constexpr std::array kForeseeing{Effect::FutureSight};
bool foresees(const Move &m) {
	return std::ranges::any_of(kForeseeing, [&](Effect e) { return m.effect == e; });
}

// The trainer AI's damaging moves: a multi-hit move counts as one strike, and level damage as the level (battle.md,
// The enemy's choice: multi-hit and level damage).
bool aiDamaging(const Move &m) {
	return damaging(m) || (foresees(m) && m.power > 0) || m.effect == Effect::Feint || ((m.effect == Effect::MultiHit || m.effect == Effect::DoubleHit || m.effect == Effect::TripleKick) && m.kind != MoveKind::Status && m.power > 1) || m.effect == Effect::LevelDamage ||
	       m.effect == Effect::SonicBoom || m.effect == Effect::DragonRage || m.effect == Effect::Counter ||
	       m.effect == Effect::MirrorCoat || m.effect == Effect::MetalBurst || m.effect == Effect::Psywave;
}

// The fixed amounts the AI estimates (battle.md, Fixed damage).
constexpr std::array<std::pair<Effect, std::uint16_t>, 2> kFixedEstimates{
	{{Effect::SonicBoom, kSonicBoomDamage}, {Effect::DragonRage, kDragonRageDamage}}};
bool fixedAmount(const Move &m) {
	return m.effect == Effect::LevelDamage || m.effect == Effect::Psywave ||
	       std::ranges::any_of(kFixedEstimates, [&](const auto &row) { return m.effect == row.first; });
}

// Whether `target` floats over move `m` of `self`'s: by Magnet Rise, or by its true Levitate (battle-moves.md, Magnet
// Rise; battle-doubles.md, Ground moves).
static bool floats(const Battler &self, const Move &m, const Battler &target) {
	return lifted(m, target) || (m.type == Type::Ground && target.ability == Ability::Levitate &&
	                             self.ability != Ability::MoldBreaker);
}

// The AI's effectiveness score of move `m` at the target: the chart's, or 0 where it floats, as the battle's type
// routine reads it.
std::uint32_t moveScore(const Scoring &c, const Move &m) {
	const Battler target = grounded(c.target, m, c.gravity);
	return floats(c.self, m, target) ? 0 : typeScore(m.type, target.types, c.data.types, kNeutralScore);
}

// Flag 1's reading of a move's effect: 40 times the same-type boost (double with Adaptability) times the chart; a
// reading the half-again boost moved off a step is folded back onto it (battle.md, Flag 1).
constexpr std::array<std::pair<std::uint32_t, std::uint32_t>, 4> kBoostFolds{
	{{120, kDoubleScore}, {240, kFourTimesScore}, {30, kHalfScore}, {15, kQuarterScore}}};
std::uint32_t boostedScore(const Scoring &c, const Move &m) {
	const Battler &self = c.self;
	const Battler target = grounded(c.target, m, c.gravity);
	if (floats(self, m, target)) {
		return 0;
	}
	std::uint32_t start = kNeutralScore;
	if (m.type == self.types[0] || m.type == self.types[1]) {
		start = self.ability == Ability::Adaptability ? start * kAdaptabilityFactor : start * kBoostTenths / kFactorUnit;
	}
	const std::uint32_t score = typeScore(m.type, target.types, c.data.types, start);
	const auto *fold = std::ranges::find(kBoostFolds, score, &std::pair<std::uint32_t, std::uint32_t>::first);
	return fold != kBoostFolds.end() ? fold->second : score;
}

// A target Leech Seed cannot take: already seeded, or Grass (battle-moves.md, Leech Seed).
bool seedless(const Battler &b) {
	return (b.moveEffects & kSeeded) != 0 || b.types[0] == Type::Grass || b.types[1] == Type::Grass;
}

// The damaging moves the AI estimates at 0 damage, so they are never its strongest (battle-moves.md, Sucker
// Punch; Recharge; Magnitude; Self-Destruct; Stockpile, Spit Up and Swallow; Wring Out; Punishment;
// battle-moves-2.md, Flare Blitz and Head Smash; Superpower).
constexpr std::array kUnestimated{Effect::SuckerPunch, Effect::Recharge, Effect::Flail, Effect::Magnitude,
                                  Effect::Selfdestruct, Effect::SpitUp, Effect::WringOut, Effect::SolarBeam,
                                  Effect::RazorWind, Effect::SkullBash, Effect::SkyAttack,
                                  Effect::Counter, Effect::MirrorCoat, Effect::Punishment, Effect::HeadSmash,
                                  Effect::OneHitKnockOut, Effect::MetalBurst, Effect::DreamEater,
                                  Effect::Superpower, Effect::Spout};
bool unestimated(const Move &m) {
	return std::ranges::find(kUnestimated, static_cast<Effect>(m.effect)) != kUnestimated.end();
}

// The moves whose power the AI works out from the compared speeds, as the battle does (battle-moves.md, Gyro
// Ball).
constexpr std::array kSpeedPowered{Effect::GyroBall};

Result<std::uint16_t> aiEstimate(const Battler &attacker, const Battler &defender, const Move &m, const Data &data,
                                 std::uint32_t attackerSpeed, std::uint32_t defenderSpeed, const Screens &screens,
                                 Weather weather, bool doubles) {
	// Psywave's estimate is a draw, made where flag 0 scores the move (drawEstimates).
	if (floats(attacker, m, defender) || unestimated(m) || m.effect == Effect::Psywave) {
		return 0;
	}
	if (std::ranges::find(kSpeedPowered, static_cast<Effect>(m.effect)) != kSpeedPowered.end()) {
		auto power = gyroPower(attackerSpeed, defenderSpeed);
		if (!power) {
			return std::unexpected(power.error());
		}
		Move powered = m;
		powered.power = static_cast<std::uint8_t>(*power);
		return estimate(attacker, defender, powered, data, screens, weather, doubles);
	}
	if (m.effect == Effect::Return || m.effect == Effect::Frustration) {
		Move powered = m;
		powered.power = friendPower(attacker, m);
		return estimate(attacker, defender, powered, data, screens, weather, doubles);
	}
	if (m.effect == Effect::WeightPower) {
		if (defender.species >= data.weights.size()) {
			return fail(std::format("battle: no weight for species {}", defender.species));
		}
		Move powered = m;
		powered.power = static_cast<std::uint8_t>(powerByWeight(data.weights[defender.species]));
		return estimate(attacker, defender, powered, data, screens, weather, doubles);
	}
	// A fixed value is 0 at a type the move cannot touch (battle.md, The enemy's choice: multi-hit and level damage).
	if (fixedAmount(m) && untouched(m, defender, data.types)) {
		return 0;
	}
	if (m.effect == Effect::LevelDamage) {
		return attacker.level;
	}
	for (const auto &[effect, amount] : kFixedEstimates) {
		if (m.effect == effect) {
			return amount;
		}
	}
	return estimate(attacker, defender, m, data, screens, weather, doubles);
}

}  // namespace pt::sim::battle
