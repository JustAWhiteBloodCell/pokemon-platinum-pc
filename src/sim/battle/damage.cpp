#include "sim/battle/damage.h"

#include <algorithm>
#include <limits>
#include <span>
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

// What a Micle Berry makes of the next move's accuracy (battle-moves.md, Held items).
constexpr std::uint32_t kAimedPercent = 120;

// The accuracy ratio by combined stage, in hundredths (battle.md, Accuracy and evasion).
constexpr std::array<std::uint16_t, kStageCount> kAccuracyRatio{33, 36, 43, 50, 60, 75, 100, 133, 166, 200, 233, 266, 300};

// A stage scales a stat by tenths, rounded down (battle.md, "Stages"): 10/40 at stage 0 up to 40/10 at 12.
constexpr std::array<std::array<std::uint8_t, 2>, 13> kStageRatio{{{10, 40},
                                                                  {10, 35},
                                                                  {10, 30},
                                                                  {10, 25},
                                                                  {10, 20},
                                                                  {10, 15},
                                                                  {10, 10},
                                                                  {15, 10},
                                                                  {20, 10},
                                                                  {25, 10},
                                                                  {30, 10},
                                                                  {35, 10},
                                                                  {40, 10}}};

}  // namespace

std::uint32_t staged(std::uint32_t stat, std::uint8_t stage) {
	return stat * kStageRatio[stage][0] / kStageRatio[stage][1];
}

std::uint32_t orderSpeed(const Battler &b) {
	const std::uint32_t s = staged(b.speed, b.stages[Speed]);
	return (b.status & kParalysed) != 0 ? s / kParalysedSpeedShare : s;
}

namespace {

// A stage as Simple reads it: twice as far from neutral, held within the stages (battle.md, Abilities).
std::uint8_t simpleStage(std::uint8_t stage) {
	return static_cast<std::uint8_t>(std::clamp(2 * stage - kNeutralStage, int{kMinStage}, int{kMaxStage}));
}

// The attacker's and the defender's stages, for damage or accuracy, after Simple and Unaware (battle.md,
// Abilities): each side's Simple doubles its own stage, then the other side's Unaware sets it neutral, Unaware
// winning. Mold Breaker in the attacker leaves out the defender's two.
std::pair<std::uint8_t, std::uint8_t> awareStages(const Battler &attacker, const Battler &defender, std::uint8_t a,
                                                  std::uint8_t d) {
	const bool defenderCounts = attacker.ability != Ability::MoldBreaker;
	if (attacker.ability == Ability::Simple) {
		a = simpleStage(a);
	}
	if (defenderCounts && defender.ability == Ability::Simple) {
		d = simpleStage(d);
	}
	if (defenderCounts && defender.ability == Ability::Unaware) {
		a = kNeutralStage;
	}
	if (attacker.ability == Ability::Unaware) {
		d = kNeutralStage;
	}
	return {a, d};
}

// Identified by Foresight (battle-moves-2.md, Foresight).
bool isIdentified(const Battler &b) {
	return (b.condition & kIdentified) != 0;
}

}  // namespace

Result<bool> hits(const Battler &attacker, const Battler &defender, const Move &move, std::uint16_t draw,
                  bool gravity, bool veiled, const Holds &holds) {
	if (move.accuracy == 0) {
		return fail("battle: a move without an accuracy (never misses?) is not measured");
	}
	// The combined stage is held within the table's stages (battle.md, Accuracy and evasion), after Simple and
	// Unaware; Mold Breaker's place there is not measured.
	const bool aware = defender.ability == Ability::Simple || defender.ability == Ability::Unaware;
	if (attacker.ability == Ability::MoldBreaker && aware &&
	    (attacker.stages[Accuracy] != kNeutralStage || defender.stages[Evasion] != kNeutralStage)) {
		return fail("battle: Mold Breaker's accuracy at Simple or Unaware is not measured");
	}
	// Miracle Eye's and Foresight's marks read a raised evasion as neutral; a lowered one still counts
	// (battle-moves-2.md: Miracle Eye; Foresight).
	const bool eyed = (defender.moveEffects & kMiracleEyed) != 0 || isIdentified(defender);
	const std::uint8_t evaded = eyed ? std::min(defender.stages[Evasion], kNeutralStage) : defender.stages[Evasion];
	const auto [accuracy, evasion] = awareStages(attacker, defender, attacker.stages[Accuracy], evaded);
	const int combined = accuracy - evasion + kNeutralStage;
	const int stage = std::clamp(combined, int{kMinStage}, int{kMaxStage});
	std::uint32_t chance = move.accuracy * std::uint32_t{kAccuracyRatio[static_cast<std::size_t>(stage)]} / kPercent;
	// Compound Eyes raises the chance after the stage's ratio (battle.md, Abilities); beside Gravity not measured.
	if (attacker.ability == Ability::CompoundEyes) {
		if (gravity) {
			return fail("battle: Compound Eyes under Gravity is not measured");
		}
		chance = chance * kCompoundEyesPercent / kPercent;
	}
	if (gravity) {
		chance = chance * kGravityAccuracyTop / kGravityAccuracyShare;
	}
	if (veiled) {
		chance = chance * kSandVeilPercent / kPercent;
	}
	// Hustle's cut of a physical move's accuracy, after Sand Veil's (battle.md, Abilities); its place against
	// Gravity's is not measured.
	if (attacker.ability == Ability::Hustle && move.kind == MoveKind::Physical) {
		if (gravity) {
			return fail("battle: Hustle under Gravity is not measured");
		}
		chance = chance * kHustleAccuracyPercent / kPercent;
	}
	// Tangled Feet halves the accuracy against its confused holder, after Hustle; Mold Breaker ignores it (battle.md,
	// Abilities).
	if (defender.ability == Ability::TangledFeet && (defender.condition & kConfusionTurns) != 0 &&
	    attacker.ability != Ability::MoldBreaker) {
		if (gravity) {
			return fail("battle: Tangled Feet under Gravity is not measured");
		}
		chance = chance * kTangledFeetPercent / kPercent;
	}
	// BrightPowder in the target's hands, then the user's Wide Lens (battle-moves.md, Held items).
	if (holds.target.effect == HoldEffect::BrightPowder) {
		chance = chance * (kPercent - holds.target.parameter) / kPercent;
	}
	if ((attacker.counters & kAimed) != 0) {
		chance = chance * kAimedPercent / kPercent;
	}
	if (holds.user.effect == HoldEffect::WideLens || holds.user.effect == HoldEffect::ZoomLens) {
		chance = chance * (kPercent + holds.user.parameter) / kPercent;
	}
	return draw % kPercent < std::min<std::uint32_t>(chance, kPercent);
}

namespace {

// The chart's rows a move reads against a defender: all of them, or those before the mark for an identified one.
std::span<const formats::move::TypeRow> rowsFor(const TypeTable &types, bool identified) {
	const std::span<const formats::move::TypeRow> rows(types.rows);
	return identified ? rows.first(std::min(types.split, rows.size())) : rows;
}

}  // namespace

std::uint8_t effectFlags(std::uint8_t attack, const std::array<std::uint8_t, 2> &defender, const TypeTable &types,
                         bool identified) {
	std::uint8_t flags = 0;
	for (const auto &row : rowsFor(types, identified)) {
		if (row.attacker != attack || (row.defender != defender[0] && row.defender != defender[1])) {
			continue;
		}
		if (row.factor == 0) {
			flags = static_cast<std::uint8_t>((flags | noneFlag) & ~(superFlag | weakFlag));
		} else if (row.factor < kFactorUnit) {
			flags = (flags & superFlag) != 0 ? static_cast<std::uint8_t>(flags & ~superFlag) : flags | weakFlag;
		} else if (row.factor > kFactorUnit) {
			flags = (flags & weakFlag) != 0 ? static_cast<std::uint8_t>(flags & ~weakFlag) : flags | superFlag;
		}
	}
	return flags;
}

Result<std::uint16_t> gyroPower(std::uint32_t user, std::uint32_t target) {
	if (user == 0) {
		return fail("battle: Gyro Ball from a user of speed 0 is not measured");
	}
	return static_cast<std::uint16_t>(std::min<std::uint64_t>(std::uint64_t{kGyroScale} * target / user + 1, kGyroCap));
}

std::uint16_t friendPower(const Battler &user, const formats::move::Move &m) {
	const std::uint16_t felt = m.effect == Effect::Frustration ? kFriendshipTop - user.friendship : user.friendship;
	const auto power = static_cast<std::uint16_t>(felt * kFriendScale / kFriendShare);
	return power == 0 ? m.power : power;
}

std::uint16_t powerByWeight(std::uint32_t weight) {
	const auto row = std::ranges::find_if(kWeightPowers, [&](const WeightRow &r) { return weight <= r.limit; });
	return row != kWeightPowers.end() ? row->power : kHeaviestPower;
}

bool lifted(const Move &move, const Battler &target) {
	return move.type == Type::Ground && (target.counters & kRiseTurns) != 0;
}

// Each Sport's mark and the type whose power it halves (battle-moves.md, Mud Sport; Water Sport).
constexpr std::array<std::pair<std::uint32_t, Type>, 2> kSports{{{kMudSport, Type::Electric}, {kWaterSport, Type::Fire}}};

std::uint32_t sportsOn(std::span<const Battler> battlers) {
	std::uint32_t on = 0;
	for (const Battler &b : battlers) {
		on |= b.moveEffects & (kMudSport | kWaterSport);
	}
	return on;
}

Move hidden(const Move &move, const Battler &user) {
	Move used = move;
	const bool normal = user.ability == Ability::Normalize;  // whatever its move, Hidden Power too (battle.md, Normalize)
	if (used.effect != Effect::HiddenPower) {
		used.type = normal ? raw(Type::Normal) : used.type;
		return used;
	}
	std::uint32_t low = 0, second = 0;
	for (unsigned i = 0; i < kIvCount; ++i) {
		const std::uint32_t iv = user.ivs >> (kIvBits * i) & kIvMask;
		low |= (iv & 1u) << i;
		second |= (iv >> 1 & 1u) << i;
	}
	used.power = static_cast<std::uint8_t>(kHiddenLeast + second * kHiddenSpan / kHiddenTop);
	std::uint32_t type = 1 + low * kHiddenTypes / kHiddenTop;
	used.type = normal ? raw(Type::Normal) : static_cast<std::uint8_t>(type >= kHiddenSkipped ? type + 1 : type);
	return used;
}

Move gifted(const Move &move, const Battler &user, std::span<const std::array<std::uint8_t, 2>> gifts) {
	Move used = move;
	if (used.effect == Effect::NaturalGift && user.item < gifts.size() && gifts[user.item][0] != 0) {
		used.power = gifts[user.item][0];
		used.type = gifts[user.item][1];
	}
	return used;
}

Move charged(const Move &move, const Battler &user) {
	Move used = move;
	if ((user.moveEffects & kCharged) != 0 && used.type == Type::Electric) {
		used.power = static_cast<std::uint8_t>(used.power * kChargeFactor);
	}
	return used;
}

Move sported(const Move &move, std::uint32_t sports) {
	Move used = move;
	for (const auto &[mark, type] : kSports) {
		if ((sports & mark) != 0 && used.type == type) {
			used.power = static_cast<std::uint8_t>(used.power / kMudSportShare);
		}
	}
	return used;
}

Battler grounded(Battler target, const Move &move, bool gravity) {
	if (gravity && move.type == Type::Ground) {
		std::ranges::replace(target.types, raw(Type::Flying), raw(Type::Normal));  // which Ground hits evenly
		if (target.ability == Ability::Levitate) {
			target.ability = 0;
		}
	}
	return target;
}

bool untouched(const Move &move, const Battler &target, const TypeTable &types) {
	return lifted(move, target) || (effectFlags(move.type, target.types, types, isIdentified(target)) & noneFlag) != 0;
}

bool superEffective(const Move &move, const Battler &defender, const TypeTable &types) {
	return (effectFlags(move.type, defender.types, types, isIdentified(defender)) & superFlag) != 0;
}

namespace {

// The move's power after Technician (battle.md, Abilities): at most 60, it rises by half, truncated, before
// Thick Fat and the pinch abilities. Struggle, the one typeless hit (playStruggle), is left as it is.
std::uint64_t techniquePower(const Battler &attacker, const Move &move, Hold hold) {
	std::uint64_t power = move.power;
	if (attacker.ability == Ability::Technician && power <= kTechnicianTop && move.type != Type::Typeless) {
		power = power * kTechnicianPercent / kPercent;
	}
	return boostedPower(hold, attacker.species, move.type, move.kind, power);
}

// `power` after a pinch ability's boost.
std::uint64_t pinched(const Battler &attacker, const Move &move, std::uint64_t power) {
	// Overgrow, Blaze, Torrent and Swarm raise their type's power by half at a third of the HP or less (battle.md,
	// Pinch abilities).
	struct Pinch {
		Ability ability;
		Type type;
	};
	constexpr std::array<Pinch, 4> pinch{
	    {{Ability::Overgrow, Type::Grass}, {Ability::Blaze, Type::Fire}, {Ability::Torrent, Type::Water}, {Ability::Swarm, Type::Bug}}};
	for (const auto &[ability, type] : pinch) {
		if (attacker.ability == ability && move.type == type && attacker.hp <= attacker.maxHp / kPinchShare) {
			power = power * kBoostTenths / kFactorUnit;
		}
	}
	return power;
}

// The move's power after Technician, then a pinch ability's boost.
std::uint64_t pinchPower(const Battler &attacker, const Move &move, Hold hold) {
	return pinched(attacker, move, techniquePower(attacker, move, hold));
}

// Whether the defender's ability halves the move's power (battle.md, Abilities): Thick Fat a Fire or Ice move's,
// Heatproof a Fire move's, unless the attacker has Mold Breaker.
bool powerHalved(const Battler &attacker, const Battler &defender, const Move &move) {
	if (attacker.ability == Ability::MoldBreaker) {
		return false;
	}
	return (defender.ability == Ability::ThickFat && (move.type == Type::Fire || move.type == Type::Ice)) ||
	       (defender.ability == Ability::Heatproof && move.type == Type::Fire);
}

// The move's power after the defender's Thick Fat or Heatproof, then a pinch ability (battle.md, Abilities): the
// power is halved, truncated, before the boost. A Normalize attacker's move is not measured.
Result<std::uint64_t> thickFatPower(const Battler &attacker, const Battler &defender, const Move &move, Hold hold) {
	if (!powerHalved(attacker, defender, move)) {
		return pinchPower(attacker, move, hold);
	}
	if (attacker.ability == Ability::Normalize) {
		return fail("battle: a Normalize move at Thick Fat or Heatproof is not measured");
	}
	// Heatproof halves after the boost, Thick Fat before it.
	return defender.ability == Ability::Heatproof
	           ? pinchPower(attacker, move, hold) / kHalvedPowerShare
	           : pinched(attacker, move, techniquePower(attacker, move, hold) / kHalvedPowerShare);
}

// Dry Skin: a Fire move's power × 125 / 100 at its holder, truncated to 16 bits, after the Sports' halving and
// before the attacker's next ability; Mold Breaker ignores it (battle.md, Abilities). Beside a pinch boost or
// Technician, whose order with it is not measured, it is refused, and so is a Water move's damage: Dry Skin takes the
// hit as Water Absorb does (effects_hit.cpp), so only an estimate asks for it, which is not measured.
constexpr std::uint64_t kDrySkinFirePercent = 125;
Result<std::uint64_t> drySkinPower(const Battler &attacker, const Battler &defender, const Move &move, Hold hold) {
	auto power = thickFatPower(attacker, defender, move, hold);
	if (!power || defender.ability != Ability::DrySkin || attacker.ability == Ability::MoldBreaker) {
		return power;
	}
	if (attacker.ability == Ability::Normalize) {
		return fail("battle: a Normalize move at Dry Skin is not measured");
	}
	if (move.type == Type::Water) {
		return fail("battle: a Water move's damage at Dry Skin is not measured (the hit is absorbed)");
	}
	if (move.type != Type::Fire) {
		return power;
	}
	if (pinchPower(attacker, move, hold) != move.power) {
		return fail("battle: a pinch boost or Technician at Dry Skin is not measured");
	}
	return (*power * kDrySkinFirePercent / kPercent) & UINT16_MAX;
}

// The power after Thick Fat and Dry Skin, then the attacker's Rivalry (battle.md, Abilities): 125/100 at a defender of
// its own gender, 75/100 at the other, truncated; nothing when either is genderless. Without the genders, or
// beside a pinch boost, it is refused.
Result<std::uint64_t> rivalryPower(const Battler &attacker, const Battler &defender, const Move &move,
                                   const std::optional<Genders> &genders, Hold hold) {
	auto power = drySkinPower(attacker, defender, move, hold);
	if (!power || attacker.ability != Ability::Rivalry) {
		return power;
	}
	if (!genders) {
		return fail("battle: Rivalry's damage without the genders is not measured");
	}
	if (pinchPower(attacker, move, hold) != move.power) {
		return fail("battle: a pinch boost beside Rivalry is not measured");
	}
	const auto [mine, theirs] = *genders;
	if (mine == formats::kGenderless || theirs == formats::kGenderless) {
		return power;
	}
	return *power * (mine == theirs ? kRivalSame : kRivalOther) / kPercent;
}

// The Attack stat before its stage, after Huge Power's or Pure Power's doubling or Hustle's half again, each kept
// to 16 bits (battle.md, Abilities).
std::uint32_t boostedAttack(const Battler &attacker) {
	if (attacker.ability == Ability::PurePower || attacker.ability == Ability::HugePower) {
		return (attacker.attack * kPurePowerFactor) & UINT16_MAX;
	}
	if (attacker.ability == Ability::Hustle) {
		return (attacker.attack * kHustleAttackPercent / kPercent) & UINT16_MAX;
	}
	if (attacker.ability == Ability::Guts && attacker.status != 0) {
		return (attacker.attack * kGutsPercent / kPercent) & UINT16_MAX;
	}
	return attacker.attack;
}

// Filter and Solid Rock: a super-effective hit's damage, when not 0, × 3 / 4 and at least 1; Mold Breaker
// ignores them (battle.md, Abilities).
constexpr std::uint64_t kFilterNumerator = 3, kFilterDenominator = 4;
std::uint64_t filtered(std::uint64_t x, const Battler &attacker, const Battler &defender, const Move &move,
                       const TypeTable &types) {
	const bool filters = defender.ability == Ability::Filter || defender.ability == Ability::SolidRock;
	if (x == 0 || !filters || attacker.ability == Ability::MoldBreaker ||
	    (effectFlags(move.type, defender.types, types, isIdentified(defender)) & superFlag) == 0) {
		return x;
	}
	return std::max<std::uint64_t>(1, x * kFilterNumerator / kFilterDenominator);
}

// Tinted Lens: a hit the chart makes weak does twice the damage, a quarter's too (battle.md, Abilities).
constexpr std::uint64_t kTintedFactor = 2;
std::uint64_t tinted(std::uint64_t x, const Battler &attacker, const Battler &defender, const Move &move, const TypeTable &types) {
	const bool weak = (effectFlags(move.type, defender.types, types, isIdentified(defender)) & weakFlag) != 0;
	return attacker.ability == Ability::TintedLens && weak ? x * kTintedFactor : x;
}

// The damage after the type chart's factors against each of the defender's types; at least 1 unless immune.
std::uint64_t typeFactored(std::uint64_t x, std::uint8_t type, const Battler &defender, const TypeTable &types) {
	bool immune = false;
	for (const auto &row : rowsFor(types, isIdentified(defender))) {
		if (row.attacker != type) {
			continue;
		}
		if (row.defender == defender.types[0] || row.defender == defender.types[1]) {
			x = x * row.factor / kFactorUnit;
			immune = immune || row.factor == 0;
		}
	}
	if (x == 0 && !immune) {
		x = 1;
	}
	return x;
}

}  // namespace

namespace {

// The formula up to the random factor: stats, power, a burn, a screen, the spread 3/4, the weather, the 2
// added and a critical hit.
Result<std::uint64_t> baseDamage(const Battler &attacker, const Battler &defender, const Move &move, bool critical,
                                 std::uint8_t random, bool spread, Screened screened, Weather weather,
                                 const std::optional<Genders> &genders, const Holds &holds) {
	if (move.kind == MoveKind::Status || move.power == 0) {
		return fail("battle: damage of a status move");
	}
	if (random < kRandomBottom || random > kRandomTop) {
		return fail(std::format("battle: a random factor of {}", random));
	}
	const bool physical = move.kind == MoveKind::Physical;
	const Stage as = physical ? Attack : SpAttack, ds = physical ? Defence : SpDefence;
	if (attacker.stages[as] > kMaxStage || defender.stages[ds] > kMaxStage) {
		return fail("battle: a stage above 12");
	}
	auto [a, d] = awareStages(attacker, defender, attacker.stages[as], defender.stages[ds]);
	// A critical hit ignores the attacker's lowered stage and the defender's raised one (battle.md, "Stages").
	if (critical) {
		a = std::max(a, kNeutralStage);
		d = std::min(d, kNeutralStage);
	}
	const std::uint64_t attack = staged(heldAttack(holds.user, attacker.species, physical, physical ? boostedAttack(attacker) : attacker.spAttack), a);
	// Marvel Scale: a holder with a status takes physical hits on its Defence x 1.5, before the stage; Mold Breaker
	// ignores it (battle.md, Abilities).
	const bool marvel = physical && defender.ability == Ability::MarvelScale && defender.status != 0 &&
	                    attacker.ability != Ability::MoldBreaker;
	if (marvel && move.effect == Effect::Selfdestruct) {
		return fail("battle: Selfdestruct at Marvel Scale with a status is not measured");
	}
	const std::uint32_t rawDefence = !physical ? defender.spDefence
	                                 : marvel  ? (defender.defence * kMarvelScalePercent / kPercent) & UINT16_MAX
	                                           : defender.defence;
	const std::uint32_t held = heldDefence(holds.target, defender.species, physical, rawDefence);
	const std::uint64_t defence =
		staged(move.effect == Effect::Selfdestruct ? held / kExplosionShare : held, d);
	if (defence == 0) {
		return fail("battle: a defence of 0");
	}
	auto power = rivalryPower(attacker, defender, move, genders, holds.user);
	if (!power) {
		return std::unexpected(power.error());
	}
	const std::uint64_t levelTerm = attacker.level * kLevelScale / kLevelShare + kLevelBase;
	std::uint64_t x = levelTerm * *power * attack / defence / kFormulaDivisor;
	if (physical && (attacker.status & kBurned) != 0 && attacker.ability != Ability::Guts) {
		x /= kBurnShare;  // battle.md, Burn and poison
	}
	if (!critical && screened == Screened::Half) {  // battle-moves.md, Reflect and Light Screen
		x /= kScreenShare;
	} else if (!critical && screened == Screened::TwoThirds) {
		x = x * kDoubleScreenTop / kDoubleScreenShare;
	}
	if (spread) {
		x = x * kSpreadTop / kSpreadShare;
	}
	// Sun favours Fire over Water, and rain Water over Fire (battle-moves.md, Sunny Day; Rain Dance and
	// Hail).
	constexpr std::array<std::tuple<Weather, Type, Type>, 2> kWeatherTypes{
		{{Weather::Sun, Type::Fire, Type::Water}, {Weather::Rain, Type::Water, Type::Fire}}};
	for (const auto &[w, favoured, cut] : kWeatherTypes) {
		if (weather == w && move.type == raw(favoured)) {
			x = x * kWeatherBoostTenths / kTenths;
		} else if (weather == w && move.type == raw(cut)) {
			x /= kWeatherCutShare;
		}
	}
	if (move.effect == Effect::SolarBeam && weather != Weather::None && weather != Weather::Sun) {
		x /= kWeatherCutShare;  // battle-moves.md, SolarBeam
	}
	if (attacker.kindled && move.type == Type::Fire) {
		x = x * kWeatherBoostTenths / kTenths;  // battle.md, Flash Fire
	}
	x += kFormulaBase;
	if (critical) {
		x *= attacker.ability == Ability::Sniper ? kSniperFactor : kCriticalFactor;  // battle.md, Sniper
	}
	// Metronome and Life Orb, after a critical hit and before the random factor (battle-moves.md, Held items)
	x = againDamage(attacker, holds.user, x);
	return holds.user.effect == HoldEffect::LifeOrb ? x * (kPercent + holds.user.parameter) / kPercent : x;
}

}  // namespace

Result<std::uint16_t> damage(const Battler &attacker, const Battler &defender, const Move &move,
                             const TypeTable &types, bool critical, std::uint8_t random, bool spread,
                             Screened screened, Weather weather, std::optional<Genders> genders,
                             const Holds &holds) {
	auto base = baseDamage(attacker, defender, move, critical, random, spread, screened, weather, genders, holds);
	if (!base) {
		return std::unexpected(base.error());
	}
	std::uint64_t x = *base * random / kPercent;
	// The same-type boost: half again, or double with Adaptability (battle.md, Abilities).
	if (move.type == attacker.types[0] || move.type == attacker.types[1]) {
		x = attacker.ability == Ability::Adaptability ? x * kAdaptabilityFactor : x * kBoostTenths / kFactorUnit;
	}
	x = typeFactored(x, move.type, defender, types);
	x = tinted(filtered(x, attacker, defender, move, types), attacker, defender, move, types);
	if (holds.user.effect == HoldEffect::ExpertBelt && superEffective(move, defender, types)) {
		x = x * (kPercent + holds.user.parameter) / kPercent;  // after Filter (battle-moves.md, Held items)
	}
	return static_cast<std::uint16_t>(std::min<std::uint64_t>(x, std::numeric_limits<std::uint16_t>::max()));
}

Result<std::uint16_t> foreseenDamage(const Battler &attacker, const Battler &defender, const Move &move,
                                     std::uint8_t random) {
	const auto none = Screened::None;
	auto base = baseDamage(attacker, defender, move, false, random, false, none, Weather::None, std::nullopt, {});
	if (!base) {
		return std::unexpected(base.error());
	}
	return static_cast<std::uint16_t>(std::min<std::uint64_t>(*base * random / kPercent,
	                                                         std::numeric_limits<std::uint16_t>::max()));
}

// The product of the chart's factors for `attack` against the defender's types, each row once, in tenths ×
// `start` / 10 at each step, as the game's helper multiplies (battle.md, The trainer's next Pokémon).
std::uint32_t typeScore(std::uint8_t attack, const std::array<std::uint8_t, 2> &defender, const TypeTable &types,
                        std::uint32_t start) {
	std::uint32_t score = start;
	for (const auto &row : types.rows) {
		if (row.attacker == attack && (row.defender == defender[0] || row.defender == defender[1])) {
			score = score * row.factor / kFactorUnit;
		}
	}
	return score;
}

}  // namespace pt::sim::battle
