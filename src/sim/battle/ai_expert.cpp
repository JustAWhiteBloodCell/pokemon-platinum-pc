// Trainer AI: flags 1 and 2, the expert scoring (battle.md, The enemy's choice).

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

// The HP shares, in kPercent of the maximum, the flag 2 blocks compare (battle.md, Flag 2).
constexpr std::uint32_t kHpHealthy = 90, kHpHurt = 70, kHpLow = 40;

// A target stage the flag 2 blocks call low (battle.md, Flag 2).
constexpr std::uint8_t kLowStage = 3, kLowAccuracy = 4;

// Brick Break's term at a target side with Reflect or Light Screen up (battle-moves-2.md, Brick Break).
constexpr int kScreenBreak = 1;

// Flag 2's Counter and Mirror Coat (battle-moves.md, Counter and Mirror Coat): the AI's own HP shares that
// cost a draw each, the odds, the changes, and the target types that end the test when the target's last move
// had no power: Normal to Steel for Counter, Fire to Dark for Mirror Coat.
constexpr std::uint32_t kCounterHurt = 50, kCounterLow = 30;
constexpr std::uint8_t kCounterLowOdds = 10, kCounterOdds = 100;
constexpr int kCounterSure = 4, kCounterChange = 1;
constexpr std::pair<Type, Type> kCounterTypes{Type::Normal, Type::Steel}, kCoatTypes{Type::Fire, Type::Dark};

// Bide's own HP threshold under flag 2 (battle-moves.md, Bide).
constexpr std::uint32_t kBideHealthy = 90;

// Flag 2's Mud Sport: +1 at an Electric target while the AI's HP is at half or more, else -1
// (battle-moves.md, Mud Sport).
constexpr std::uint32_t kSportHealthy = 50;
constexpr int kSportChange = 1;

// Flag 2's weather moves: -1 below this share of HP in percent, else +1 with another weather up (battle.md,
// Sunny Day; Rain Dance and Hail).
constexpr std::uint32_t kWeatherHealthy = 40;
constexpr int kWeatherChange = 1;

// Flag 2's change to a drain move the target resists (battle.md, Drain).
constexpr int kResistedDrain = -3;
// Flag 2's Blizzard (battle-moves.md, Thunder and Blizzard): at a target that resists it or is immune a draw for -3,
// else +1 in hail.
constexpr int kResistedBlizzard = -3, kBlizzardInHail = 1;

// Flag 2's Brine (battle-moves.md, Brine): -1 at a target it does not hurt fully; at a target's HP share at most
// this, +1 and a draw for another +1.
constexpr std::uint32_t kBrineLowHp = 50;

// Flag 2's Psych Up (battle-moves.md, Psych Up): a target stage past this is worth taking; the changes for
// its own stages low.
constexpr std::uint8_t kPsychHighStage = kNeutralStage + 2;
constexpr int kPsychOwnLow = 1, kPsychOwnEvasionLow = 2;
constexpr int kBrineChange = 1;

// Flag 2's Fling with nothing to throw at a target that resists it (battle-moves.md, Fling).
constexpr int kFlingResisted = -1;

// Flag 2's Gravity (battle-moves.md, Gravity): the AI's own HP percentage below which a grounded target is left
// alone, the odds of the draw for +1, and the change.
constexpr std::uint32_t kGravityHealthy = 60;
constexpr std::uint8_t kGravityOdds = 64;
constexpr int kGravityFavour = 1;

// Flag 2's Gravity: a load of the target's ability (a draw for a species with two), then at a target that floats
// (Levitate, the Flying type or Magnet Rise) a draw for +1; at a grounded one, with its own HP at 60% or more, a
// first draw below 128 leads to that draw. A species with Levitate as one of two is refused until it is shown.
Result<void> scoreGravity(Scoring &c, std::size_t s) {
	const Battler &target = c.target;
	if (target.species >= c.data.species.size()) {
		return fail(std::format("battle: no species {}", target.species));
	}
	const auto &pair = c.data.species[target.species].abilities;
	const std::uint8_t shown = c.targetShown;  // battle.md, The AI's memory of an ability
	const bool two = shown == 0 && pair[0] != 0 && pair[1] != 0;
	const bool either = shown != 0 ? shown == raw(Ability::Levitate)
	                               : pair[0] == raw(Ability::Levitate) || pair[1] == raw(Ability::Levitate);
	if (two && !std::ranges::contains(kAlwaysKnown, static_cast<Ability>(target.ability))) {
		if (either) {
			return fail("battle: trainer AI flag 2 with Gravity at a foe that may have Levitate is not measured");
		}
		c.rng.next();  // the load
	}
	const bool floating = (!two && either) || std::ranges::contains(target.types, raw(Type::Flying)) ||
	                      (target.moveEffects & kMagnetRisen) != 0;
	if (floating) {
		c.chance(s, kGravityOdds, kGravityFavour);
	} else if (hpPercent(c.self) >= kGravityHealthy && !c.chance(s, kHalfOdds, 0)) {
		c.chance(s, kGravityOdds, kGravityFavour);
	}
	return {};
}

// Flag 2's Wake-Up Slap (battle-moves.md, Wake-Up Slap): at a target it does not hurt fully, and at a sleeping one.
constexpr int kSlapResisted = -1, kSlapAsleep = 1;

// Flag 2's Recycle (battle-moves.md, Recycle): the used-up items it draws for, the rest -2.
constexpr std::array<std::uint16_t, 3> kRecycleWorth{150, 157, 207};
constexpr int kRecycleFavour = 1;

// Flag 2's Memento (battle-moves.md, Memento): the target's evasion stages that cost -1, and a draw for
// another; the AI's own HP percentages it reads; the changes.
constexpr std::uint8_t kMementoEvasive = kNeutralStage + 1, kMementoVeryEvasive = kNeutralStage + 4;
constexpr std::uint32_t kMementoHealthy = 80, kMementoHalf = 50, kMementoLow = 30;
constexpr int kMementoHealthyFall = -3, kMementoChange = 1;

// Flag 2's Leaf Storm (battle-moves.md, Leaf Storm): the AI's own HP percentages above which it keeps its
// score, as the target moves first or not (`guess`), and the change.
constexpr std::uint32_t kFallHealthyFirst = 80, kFallHealthy = 60;
constexpr int kFallChange = -1;

// Flag 2's Wring Out (battle-moves.md, Wring Out): the target's HP percentages it reads, the draw's odds and
// the changes.
constexpr std::uint32_t kWringLow = 50, kWringHigh = 85;
constexpr std::uint8_t kWringOdds = 25;
constexpr int kWringChange = 1, kWringFullSlower = 2;

// Flag 2's SolarBeam (battle-moves.md, SolarBeam): the Power Herb it reads, the AI's own HP percentage at or
// below which it costs -1, and the changes.
constexpr std::uint16_t kPowerHerb = 271;
constexpr std::uint32_t kBeamLowHp = 38;
// Flag 2's Recover block (battle-moves.md, Recover): its changes, the HP below which it goes on with no draw, and
// the odds of each draw.
constexpr int kHealFull = -3, kHealSlower = -8, kHealWorth = 2;
constexpr std::uint32_t kHealLowHp = 70, kFullPercent = 100;
constexpr std::uint8_t kHealOnOdds = 30, kHealWorthOdds = 20;
constexpr std::uint8_t kHealSeenEffect = 195;
// Flag 2's Refresh (battle-moves.md, Refresh): the change at a target below half its HP.
constexpr std::uint32_t kRefreshTargetHp = 50;
constexpr std::uint8_t kSwiftFar = 4, kSwiftNear = 2, kSwiftOdds = 100;
constexpr int kSwiftChange = 1;
constexpr std::uint32_t kRechargeFirstHp = 60, kRechargeSecondHp = 40;
constexpr std::uint8_t kRechargeTruantOdds = 80;
constexpr int kRechargeChange = -1, kRechargeTruant = 1;
// The confusing moves' ladder of the target's HP (battle-moves.md, Swagger).
constexpr std::array<std::uint32_t, 3> kConfuseSteps{70, 50, 30};
constexpr std::uint8_t kConfuseOdds = 128;
constexpr int kConfuseChange = -1, kSwaggerFavour = 1;
constexpr std::uint16_t kPsychUpMove = 244;
// Close Combat (battle-moves.md, Close Combat): the HP the AI keeps it at, by the order.
constexpr std::uint32_t kCombatFirstHp = 80, kCombatSecondHp = 60;
constexpr int kCombatChange = -1;
constexpr int kHammerResisted = -1, kHammerSlower = 1;  // Hammer Arm
constexpr std::uint8_t kKnockOutOdds = 192;              // a one-hit knock-out's draw
constexpr std::uint32_t kDrumFull = 90;                  // Belly Drum's HP percent
constexpr int kDrumHurt = -2;
// Pursuit (battle-moves.md, Pursuit): the draw's odds and change, and the move a target may flee with.
constexpr std::uint8_t kPursuitOdds = 128;
constexpr int kPursuitFavour = 1;
constexpr std::uint8_t kMainMoveOdds = 128;  // flag 2's attack drops at the target's last move's class
constexpr std::uint16_t kUTurnMove = 369;
// Toxic and Leech Seed (battle-moves.md, Toxic): the HP at which each side's draw for -3 comes, its odds, and the
// stalling effects (14 and Protect's) whose draw for +2 is not measured.
constexpr std::uint32_t kDrainHp = 50;
constexpr std::uint8_t kDrainOdds = 50;
constexpr int kDrainLow = -3;
constexpr std::array<std::uint16_t, 2> kStallEffects{14, raw(Effect::Protect)};
constexpr int kRefreshChange = -1;  // the effect whose seen use skips the middle draw (not read further)
constexpr int kBeamChange = 2, kBeamLow = -1;

// Flag 2's Last Resort (battle-moves.md, Last Resort): -1 resisted, +1 when it would work.
constexpr int kResortChange = 1;

// Flag 2's Role Play (battle-moves.md, Role Play): the abilities it seeks, the draw's odds and the changes.
constexpr std::array kRolePlaySought{
	Ability::SpeedBoost, Ability::BattleArmor, Ability::SandVeil, Ability::Static, Ability::FlashFire,
	Ability::WonderGuard, Ability::EffectSpore, Ability::SwiftSwim, Ability::HugePower, Ability::RainDish,
	Ability::CuteCharm, Ability::ShedSkin, Ability::MarvelScale, Ability::PurePower, Ability::Chlorophyll,
	Ability::ShieldDust, Ability::Adaptability, Ability::MagicGuard, Ability::MoldBreaker, Ability::SuperLuck,
	Ability::Unaware, Ability::TintedLens, Ability::Filter, Ability::SolidRock, Ability::Reckless};
constexpr std::uint32_t kRolePlayOdds = 50;
constexpr int kRolePlayWorth = 2, kRolePlayNone = -1;

// The chance steps' thresholds (battle.md, Flag 2; Flag 3; The flags; Flag 7; Flag 10): a step passes when the
// draw's low byte is at least it.
// Flag 2's Stealth Rock draws: the first, and the second with Roar or Whirlwind known (battle-moves.md,
// Stealth Rock).
constexpr std::uint8_t kRockOdds = 128, kRoarOdds = 64;

// Flag 2's Roar and Whirlwind (battle-moves.md, Roar and Whirlwind): at a target in for more than 3 turns, a
// draw at 64 and one at 128, each for +2; else at a target's stage above +2 or rocks on its side, one at 128
// for +2; else -3.
constexpr std::uint32_t kRoarSettledTurns = 3;
constexpr int kRoarFavour = 2, kRoarDisfavour = -3;
constexpr std::uint8_t kRoarRaisedStage = kNeutralStage + 2;
constexpr std::array kRoarStages{Attack, Defence, SpAttack, SpDefence, Evasion};
constexpr std::array kPsychExpertStages{Attack, Defence, SpAttack, SpDefence};
// Flag 2's Power Swap and Guard Swap (battle-moves.md, Power Swap and Guard Swap): a start level by the target's
// lead in the first stage (rows: 4 or more, 2 or 3, 1, 0) and in the second (columns: 4 or more, 2 or 3, 1, 0,
// below 0); a lead below 0 in the first gives none. From the level down, a draw at 128 that passes gives +level.
constexpr std::array<std::array<int, 5>, 4> kSwapLevels{{{5, 4, 0, 3, 0}, {4, 3, 0, 2, 0}, {3, 2, 0, 1, 0},
                                                         {3, 2, 1, 0, 0}}};

constexpr std::uint8_t kSuckerOdds = 51, kSuckerStrongOdds = 80;
// Flag 1's strongest move short of a knock-out at a four-times reading (battle.md, Flag 1's type reading): a
// draw for +2.
constexpr std::uint8_t kStrongestFourTimesOdds = 80;
constexpr int kFourTimesWorth = 2;
constexpr int kSuckerChange = -2;

// Flag 1: a knock-out gains, a weaker move loses (battle.md, The flags).
Result<void> scoreAttack(Scoring &c, std::size_t s, const Move &m) {
	if (!aiDamaging(m)) {
		// A status move takes the strongest move's draw by its type (battle.md, Flag 1's type reading).
		if (boostedScore(c.self, m, c.target, c.data) == kFourTimesScore) {
			c.chance(s, kStrongestFourTimesOdds, kFourTimesWorth);
		}
		return {};
	}
	// Sucker Punch and Self-Destruct, estimated at 0 so never a knock-out: a draw for -2, then at four times a draw
	// for +2 (battle-moves.md: Sucker Punch; Self-Destruct).
	if (m.effect == Effect::SuckerPunch || m.effect == Effect::Selfdestruct) {
		c.chance(s, kSuckerOdds, kSuckerChange);
		if (boostedScore(c.self, m, c.target, c.data) == kFourTimesScore) {
			c.chance(s, kSuckerStrongOdds, -kSuckerChange);
		}
		return {};
	}
	if (c.estimated[s] >= c.target.hp) {
		c.score[s] += m.effect == Effect::PriorityDamage ? score::kQuickKnockOut : score::kKnockOut;
	} else if (c.estimated[s] != 0 && c.estimated[s] < c.best) {
		// -1 for a weaker move, not for one estimated at 0 (battle-moves.md, Magnitude).
		c.score[s] += score::kWeaker;
	} else if (boostedScore(c.self, m, c.target, c.data) == kFourTimesScore) {
		// The strongest move short of a knock-out, read as four times: a draw for +2 (battle.md, Flag 1's type
		// reading).
		c.chance(s, kStrongestFourTimesOdds, kFourTimesWorth);
	}
	return {};
}

// Flag 2's Wring Out (battle-moves.md, Wring Out): -1 at a target it does not hurt fully, or below half HP;
// at full HP +1 with the target faster, else +2, then a draw for +1; above 85% a draw for +1. Equal speeds
// at full HP are refused: the game's turn-order test draws on a tie.
Result<void> scoreWringOut(Scoring &c, std::size_t s, const Move &m) {
	const std::uint32_t theirs = hpPercent(c.target);
	if (boostedScore(c.self, m, c.target, c.data) <= kHalfScore || theirs < kWringLow) {
		c.score[s] -= kWringChange;
	} else if (c.target.hp == c.target.maxHp) {
		const auto targetSpeed = aiSpeed(c.target, c.winds[1]), selfSpeed = aiSpeed(c.self, c.winds[0]);
		if (targetSpeed == selfSpeed) {
			return fail("battle: trainer AI flag 2 with Wring Out at equal speeds is not measured");
		}
		c.score[s] += targetSpeed > selfSpeed ? kWringChange : kWringFullSlower;
		c.chance(s, kWringOdds, kWringChange);
	} else if (theirs > kWringHigh) {
		c.chance(s, kWringOdds, kWringChange);
	}
	return {};
}

// Flag 2's Memento (battle-moves.md, Memento): -1 at a target's evasion past +0, a draw for another -1 past
// +3; then by the AI's own HP: at 80% or more, unless the target moves first (`guess`), a draw for -3; above
// half, a draw for -1; else a draw for +1, and at 30% or less another. Equal speeds are refused.
Result<void> scoreMemento(Scoring &c, std::size_t s) {
	const std::uint32_t own = hpPercent(c.self);
	const auto targetSpeed = aiSpeed(c.target, c.winds[1]), selfSpeed = aiSpeed(c.self, c.winds[0]);
	if (own >= kMementoHealthy && targetSpeed == selfSpeed) {
		return fail("battle: trainer AI flag 2 with Memento at equal speeds is not measured");
	}
	if (c.target.stages[Evasion] >= kMementoEvasive) {
		c.score[s] += -kMementoChange;
		if (c.target.stages[Evasion] >= kMementoVeryEvasive) {
			c.chance(s, kHalfOdds, -kMementoChange);
		}
	}
	if (own >= kMementoHealthy && targetSpeed < selfSpeed) {
		c.chance(s, kFlag2Odds, kMementoHealthyFall);
	} else if (own > kMementoHalf) {
		c.chance(s, kFlag2Odds, -kMementoChange);
	} else {
		c.chance(s, kHalfOdds, kMementoChange);
		if (own <= kMementoLow) {
			c.chance(s, kFlag2Odds, kMementoChange);
		}
	}
	return {};
}

// Flag 2's Counter and Mirror Coat (battle-moves.md, Counter and Mirror Coat), the test ending at its first
// result: -1 at a target asleep, infatuated or confused; a draw for -1 at 30% of its own HP or less and
// another at half or less; a draw for +4 knowing the other of the pair; a draw for +1 at a taunted target;
// then by the target's last move: with no power (or none yet), the target's types, a draw, and a draw for +4;
// with power, -1 for the other class, else a draw for +1.
void scoreCounter(Scoring &c, std::size_t s, const Move &m) {
	const bool counter = m.effect == Effect::Counter;
	const Battler &target = c.target;
	if ((target.status & kSleepBits) != 0 || (target.condition & (kInfatuation | kConfusionTurns)) != 0) {
		c.score[s] -= kCounterChange;
		return;
	}
	const std::uint32_t own = hpPercent(c.self);
	if (own <= kCounterLow) {
		c.chance(s, kCounterLowOdds, -kCounterChange);
	}
	if (own <= kCounterHurt) {
		c.chance(s, kCounterOdds, -kCounterChange);
	}
	const Effect other = counter ? Effect::MirrorCoat : Effect::Counter;
	const bool pair =
		std::ranges::any_of(c.moves, [&](const Move *k) { return k != nullptr && k->effect == other; });
	if (pair) {
		c.chance(s, kCounterOdds, kCounterSure);
		return;
	}
	if (c.targetTaunted) {
		c.chance(s, kCounterOdds, kCounterChange);
	}
	const bool known = c.targetLast != 0 && c.targetLast < c.data.moves.size();
	const Move *last = known ? &c.data.moves[c.targetLast] : nullptr;
	if (last == nullptr || last->power == 0) {
		const auto [first, end] = counter ? kCounterTypes : kCoatTypes;
		const auto among = [&](std::uint8_t t) { return t >= raw(first) && t <= raw(end); };
		if (among(target.types[0]) || among(target.types[1])) {
			return;
		}
		if (c.chance(s, kFlag2Odds, 0)) {
			c.chance(s, kCounterOdds, kCounterSure);
		}
		return;
	}
	const MoveKind answers = counter ? MoveKind::Physical : MoveKind::Special;
	if (last->kind != raw(answers)) {
		c.score[s] -= kCounterChange;
	} else {
		c.chance(s, kCounterOdds, kCounterChange);
	}
}

// Flag 2's stat-drop blocks (battle.md, Flag 2), Bide's (battle-moves.md, Bide) and a resisted drain's
// (battle.md, Drain).
Result<void> scoreExpert(Scoring &c, std::size_t s, const Move &m) {
	const Battler &self = c.self, &target = c.target;
	const std::uint32_t own = hpPercent(self), theirs = hpPercent(target);
	if (m.effect == Effect::Counter || m.effect == Effect::MirrorCoat) {
		scoreCounter(c, s, m);
	}
	if (m.effect == Effect::Bide && own <= kBideHealthy) {
		c.score[s] += kDisfavour;
	}
	if (m.effect == Effect::BrickBreak &&
	    std::ranges::any_of(c.targetScreens, [](Screened up) { return up != Screened::None; })) {
		c.score[s] += kScreenBreak;
	}
	// A high critical-hit ratio (battle-moves-2.md, Slash): nothing at a target that resists it or is immune; a draw
	// for +1 when it is super effective; when neutral, a first draw that must pass before that one.
	if (m.effect == Effect::HighCritical) {
		const std::uint32_t factor = moveScore(m, target, c.data);  // the chart alone (battle.md, Flag 1's type reading)
		if (factor >= kDoubleScore || (factor == kNeutralScore && c.chance(s, kHalfOdds, 0))) {
			c.chance(s, kHalfOdds, 1);
		}
	}
	if (m.effect == Effect::Drain && boostedScore(c.self, m, target, c.data) <= kHalfScore) {
		c.chance(s, kFlag2Odds, kResistedDrain);
	}
	if (m.effect == Effect::Blizzard) {
		if (boostedScore(c.self, m, target, c.data) <= kHalfScore) {
			c.chance(s, kFlag2Odds, kResistedBlizzard);
		} else if (c.weather == Weather::Hail) {
			c.score[s] += kBlizzardInHail;
		}
	}
	// Psych Up (battle-moves.md, Psych Up): -2 with no target stage past +2; else +1 with one of its own below
	// +1 and +2 with its evasion below +1; else a draw for -2.
	if (m.effect == Effect::PsychUp) {
		const auto high = [&](Stage k) { return target.stages[k] > kPsychHighStage; };
		const auto low = [&](Stage k) { return self.stages[k] <= kNeutralStage; };
		if (!std::ranges::any_of(kPsychExpertStages, high) && !high(Evasion)) {
			c.score[s] += kDisfavour;
		} else if (std::ranges::any_of(kPsychExpertStages, low)) {
			c.score[s] += kPsychOwnLow;
		} else if (low(Evasion)) {
			c.score[s] += kPsychOwnEvasionLow;
		} else {
			c.chance(s, kFlag2Odds, kDisfavour);
		}
	}
	// Belly Drum: -2 below 90% of its HP; no draw (battle-moves.md, Belly Drum).
	if (m.effect == Effect::BellyDrum && own < kDrumFull) {
		c.score[s] += kDrumHurt;
	}
	if (m.effect == Effect::PowerSwap || m.effect == Effect::GuardSwap) {
		const bool power = m.effect == Effect::PowerSwap;
		const auto lead = [&](Stage k) { return int{target.stages[k]} - int{self.stages[k]}; };
		const int first = lead(power ? Attack : Defence), second = lead(power ? SpAttack : SpDefence);
		const auto band = [](int d) { return d >= 4 ? 0 : d >= 2 ? 1 : d == 1 ? 2 : d == 0 ? 3 : 4; };
		const auto row = static_cast<std::size_t>(band(first)), column = static_cast<std::size_t>(band(second));
		int level = first < 0 ? 0 : kSwapLevels[row][column];
		for (; level > 0; --level) {
			if (c.chance(s, kHalfOdds, level)) {
				break;
			}
		}
	}
	// Fling with nothing to throw (battle-moves.md, Fling): -1 at a target it does not hurt fully, else -2.
	// Recycle (battle-moves.md, Recycle): a draw for +1 with one of three items used up, else -2.
	// Wake-Up Slap: -1 at a target it does not hurt fully, else +1 at a sleeping one; no draw.
	if (m.effect == Effect::WakeUpSlap) {
		if (boostedScore(c.self, m, target, c.data) <= kHalfScore) {
			c.score[s] += kSlapResisted;
		} else if ((target.status & kSleepTurns) != 0) {
			c.score[s] += kSlapAsleep;
		}
	}
	if (m.effect == Effect::Gravity) {
		if (auto r = scoreGravity(c, s); !r) {
			return r;
		}
	}
	if (m.effect == Effect::Recycle) {
		if (std::ranges::contains(kRecycleWorth, c.usedItem)) {
			c.chance(s, kFlag2Odds, kRecycleFavour);
		} else {
			c.score[s] += kDisfavour;
		}
	}
	// Leaf Storm (battle-moves.md, Leaf Storm): -1 at a target it does not hurt fully; else -1 unless its own
	// HP is above 80% with the target moving first, or above 60% with it not. No draw.
	if (m.effect == Effect::SpAttackFall) {
		const auto targetSpeed = aiSpeed(target, c.winds[1]), selfSpeed = aiSpeed(self, c.winds[0]);
		if (boostedScore(c.self, m, target, c.data) <= kHalfScore) {
			c.score[s] += kFallChange;
		} else if (targetSpeed == selfSpeed) {
			return fail("battle: trainer AI flag 2 with Leaf Storm at equal speeds is not measured");
		} else if (own <= (targetSpeed > selfSpeed ? kFallHealthyFirst : kFallHealthy)) {
			c.score[s] += kFallChange;
		}
	}
	// Recover, Soft-Boiled and Milk Drink (battle-moves.md, Recover): -3 at full HP; -8 when the target moves
	// first; else, at 70% or more, a draw that gives -3 and ends at 30 or more; then a draw that ends below 100,
	// and one that gives +2 at 20 or more. A target seen using an effect-195 move skips the middle draw: refused.
	// Morning Sun, Synthesis and Moonlight: the same, after -2 in rain, sand or hail (battle-moves.md, Morning Sun).
	// Swallow: the same, the count not read (battle-moves.md, Stockpile, Spit Up and Swallow).
	if (m.effect == Effect::MorningSun &&
	    (c.weather == Weather::Rain || c.weather == Weather::Sand || c.weather == Weather::Hail)) {
		c.score[s] += kDisfavour;
	}
	if (m.effect == Effect::Recover || m.effect == Effect::MorningSun || m.effect == Effect::Swallow) {
		const auto targetSpeed = aiSpeed(target, c.winds[1]), selfSpeed = aiSpeed(self, c.winds[0]);
		const bool snatcher = std::ranges::any_of(c.targetSeen, [&](std::uint16_t id) {
			return id != 0 && id < c.data.moves.size() && c.data.moves[id].effect == kHealSeenEffect;
		});
		if (own == kFullPercent) {
			c.score[s] += kHealFull;
		} else if (targetSpeed == selfSpeed || snatcher) {
			return fail("battle: trainer AI flag 2 with Recover at equal speeds or at a target seen using an "
			            "effect-195 move is not measured");
		} else if (targetSpeed < selfSpeed) {
			c.score[s] += kHealSlower;
		} else if (own < kHealLowHp || !c.chance(s, kHealOnOdds, kHealFull)) {
			c.chance(s, kHealWorthOdds, kHealWorth);
		}
	}
	// Swift (battle-moves.md, Swift): +1 at a target's evasion above +4 or its own accuracy below -4, then a draw for
	// +1; the draw alone above +2 or below -2.
	if (m.effect == Effect::NeverMiss) {
		const std::uint8_t evasion = c.target.stages[Evasion], accuracy = c.self.stages[Accuracy];
		if (evasion > kNeutralStage + kSwiftFar || accuracy < kNeutralStage - kSwiftFar) {
			c.score[s] += kSwiftChange;
			c.chance(s, kSwiftOdds, kSwiftChange);
		} else if (evasion > kNeutralStage + kSwiftNear || accuracy < kNeutralStage - kSwiftNear) {
			c.chance(s, kSwiftOdds, kSwiftChange);
		}
	}
	// Hyper Beam (battle-moves.md, Hyper Beam): -1 at a target that resists it; with Truant a draw for +1; else -1
	// at 60% of its own HP or more when the target moves first, or above 40% when the AI does.
	if (m.effect == Effect::Recharge) {
		const auto targetSpeed = aiSpeed(target, c.winds[1]), selfSpeed = aiSpeed(self, c.winds[0]);
		if (boostedScore(c.self, m, target, c.data) <= kHalfScore) {
			c.score[s] += kRechargeChange;
		} else if (self.ability == raw(Ability::Truant)) {
			c.chance(s, kRechargeTruantOdds, kRechargeTruant);
		} else {
			// The order test draws once at equal speeds and never reads the target first (battle-moves.md, Recharge).
			if (targetSpeed == selfSpeed) {
				c.rng.next();
			}
			if (targetSpeed > selfSpeed ? own >= kRechargeFirstHp : own > kRechargeSecondHp) {
				c.score[s] += kRechargeChange;
			}
		}
	}
	// Confuse Ray and Swagger (battle-moves.md, Swagger): Swagger first a draw for +1; then at the target's
	// HP at 70% or less a draw for -1, and -1 more at 50% or less and again at 30% or less.
	if (m.effect == Effect::Confuse || m.effect == Effect::Swagger) {
		if (m.effect == Effect::Swagger) {
			if (std::ranges::find(self.moves, kPsychUpMove) != self.moves.end()) {
				return fail("battle: trainer AI flag 2 with Swagger beside Psych Up is not measured");
			}
			c.chance(s, kConfuseOdds, kSwaggerFavour);
		}
		if (theirs <= kConfuseSteps[0]) {
			c.chance(s, kConfuseOdds, kConfuseChange);
			for (std::size_t step = 1; step < kConfuseSteps.size() && theirs <= kConfuseSteps[step]; ++step) {
				c.score[s] += kConfuseChange;
			}
		}
	}
	// Close Combat: -1 at a target that resists it; else -1 at 80% of its own HP or less when the target moves
	// first, or 60% or less when the AI does. At equal speeds the order test draws once and reads the AI first.
	if (m.effect == Effect::LowerOwnDefences) {
		const auto targetSpeed = aiSpeed(target, c.winds[1]), selfSpeed = aiSpeed(self, c.winds[0]);
		if (boostedScore(c.self, m, target, c.data) <= kHalfScore) {
			c.score[s] += kCombatChange;
		} else {
			if (targetSpeed == selfSpeed) {
				c.rng.next();
			}
			if (own <= (targetSpeed > selfSpeed ? kCombatFirstHp : kCombatSecondHp)) {
				c.score[s] += kCombatChange;
			}
		}
	}
	// A one-hit knock-out: +1 when a draw at 192 fails (battle-moves.md, Horn Drill).
	if (m.effect == Effect::OneHitKnockOut) {
		c.chance(s, kKnockOutOdds, 1);
	}
	// Hammer Arm: -1 at a target that resists it; else +1 when the target moves first. At equal speeds the order
	// test draws once and reads the AI first (battle-moves.md, Hammer Arm).
	if (m.effect == Effect::HammerArm) {
		const auto targetSpeed = aiSpeed(target, c.winds[1]), selfSpeed = aiSpeed(self, c.winds[0]);
		if (boostedScore(c.self, m, target, c.data) <= kHalfScore) {
			c.score[s] += kHammerResisted;
		} else {
			if (targetSpeed == selfSpeed) {
				c.rng.next();
			}
			if (targetSpeed > selfSpeed) {
				c.score[s] += kHammerSlower;
			}
		}
	}
	// Pursuit: a draw for +1 when the AI's battler came in this turn or at a Ghost or Psychic target; another at
	// a target seen using U-turn (refused).
	if (m.effect == Effect::Pursuit) {
		if (std::ranges::contains(c.targetSeen, kUTurnMove)) {
			return fail("battle: trainer AI flag 2 with Pursuit at a target seen using U-turn is not measured");
		}
		if (!c.settled || std::ranges::any_of(target.types, [](std::uint8_t t) {
			    return t == raw(Type::Ghost) || t == raw(Type::Psychic);
		    })) {
			c.chance(s, kPursuitOdds, kPursuitFavour);
		}
	}
	// Toxic and Leech Seed: with a damaging move of its own, a draw for -3 at its own HP at half or less and another
	// at the target's. Knowing a stalling move, a draw for +2 (refused).
	if (m.effect == Effect::Toxic || m.effect == Effect::LeechSeed) {
		const bool damaging = std::ranges::any_of(self.moves, [&](std::uint16_t id) {
			return id != 0 && id < c.data.moves.size() && aiDamaging(c.data.moves[id]);
		});
		if (damaging) {
			if (own <= kDrainHp) {
				c.chance(s, kDrainOdds, kDrainLow);
			}
			if (theirs <= kDrainHp) {
				c.chance(s, kDrainOdds, kDrainLow);
			}
		}
		if (std::ranges::any_of(self.moves, [&](std::uint16_t id) {
			    return id != 0 && id < c.data.moves.size() &&
			           std::ranges::find(kStallEffects, c.data.moves[id].effect) != kStallEffects.end();
		    })) {
			return fail("battle: trainer AI flag 2 with Toxic or Leech Seed beside a stalling move is not measured");
		}
	}
	if (auto r = scoreExpertTurns(c, s, m); !r) {
		return r;
	}
	// Embargo (battle-moves.md, Embargo): a draw for +1.
	if (m.effect == Effect::Embargo) {
		c.chance(s, kHalfOdds, 1);
	}
	// Refresh (battle-moves.md, Refresh): -1 at a target below half its HP. No draw.
	if (m.effect == Effect::Refresh && theirs < kRefreshTargetHp) {
		c.score[s] += kRefreshChange;
	}
	// SolarBeam (battle-moves.md, SolarBeam), first match: -2 at a target it does not hurt fully; +2 in sun;
	// +2 holding a Power Herb; -2 at a target seen using Protect (refused); -1 at 38% of its own HP or less. No
	// draw.
	if (m.effect == Effect::SolarBeam) {
		const bool guarding = std::ranges::any_of(c.targetSeen, [&](std::uint16_t id) {
			return id != 0 && id < c.data.moves.size() && c.data.moves[id].effect == raw(Effect::Protect);
		});
		if (boostedScore(c.self, m, target, c.data) <= kHalfScore) {
			c.score[s] -= kBeamChange;
		} else if (c.weather == Weather::Sun || self.item == kPowerHerb) {
			c.score[s] += kBeamChange;
		} else if (guarding) {
			return fail("battle: trainer AI flag 2 with SolarBeam at a target seen using Protect is not "
			            "measured");
		} else if (own <= kBeamLowHp) {
			c.score[s] += kBeamLow;
		}
	}
	// Last Resort (battle-moves.md, Last Resort): -1 at a target it does not hurt fully, else +1 when it
	// would work. No draw.
	if (m.effect == Effect::LastResort) {
		if (boostedScore(c.self, m, target, c.data) <= kHalfScore) {
			c.score[s] -= kResortChange;
		} else if (lastResortReady(self, c.usedMoves)) {
			c.score[s] += kResortChange;
		}
	}
	// Role Play (battle-moves.md, Role Play): -1 when the AI already has a sought ability; else a 50% draw
	// for +2 at a target with one, -1 at one without. The AI reads the target's species' ability, or the one
	// it has seen: a species with two, or a battler whose ability is not its species' own, is refused.
	if (m.effect == Effect::RolePlay) {
		const auto sought = [](std::uint8_t a) {
			return std::ranges::contains(kRolePlaySought, static_cast<Ability>(a));
		};
		if (sought(self.ability)) {
			c.score[s] += kRolePlayNone;
		} else if (target.species >= c.data.species.size()) {
			return fail(std::format("battle: no species {}", target.species));
		} else if (const auto &kinds = c.data.species[target.species].abilities;
		           (kinds[1] != 0 && kinds[1] != kinds[0]) || kinds[0] != target.ability) {
			return fail("battle: trainer AI flag 2 with Role Play at a species of two abilities, or at one "
			            "whose ability has changed, is not measured");
		} else if (sought(target.ability)) {
			c.chance(s, kRolePlayOdds, kRolePlayWorth);
		} else {
			c.score[s] += kRolePlayNone;
		}
	}
	if (m.effect == Effect::WringOut) {
		if (auto r = scoreWringOut(c, s, m); !r) {
			return r;
		}
	}
	if (m.effect == Effect::Memento) {
		if (auto r = scoreMemento(c, s); !r) {
			return r;
		}
	}
	if (m.effect == Effect::Fling) {
		c.score[s] += boostedScore(c.self, m, target, c.data) <= kHalfScore ? kFlingResisted : kDisfavour;
	}
	if (m.effect == Effect::Brine) {
		if (boostedScore(c.self, m, target, c.data) <= kHalfScore) {
			c.score[s] -= kBrineChange;
		} else if (theirs <= kBrineLowHp) {
			c.score[s] += kBrineChange;
			c.chance(s, kHalfOdds, kBrineChange);
		}
	}
	// The Sports: +1 at a target of the type they weaken, else -1, and -1 under half HP (battle-moves.md, Mud
	// Sport; Water Sport).
	constexpr std::array<std::pair<Effect, Type>, 2> kSportTargets{{{Effect::MudSport, Type::Electric},
	                                                                 {Effect::WaterSport, Type::Fire}}};
	for (const auto &[sport, weakened] : kSportTargets) {
		if (m.effect == sport) {
			const bool hit = std::ranges::contains(target.types, raw(weakened));
			c.score[s] += own >= kSportHealthy && hit ? kSportChange : -kSportChange;
		}
	}
	if (m.effect == Effect::Roar) {
		const bool raised =
			std::ranges::any_of(kRoarStages, [&](Stage k) { return target.stages[k] > kRoarRaisedStage; });
		if (c.targetTurnsIn > kRoarSettledTurns) {
			c.chance(s, kRoarOdds, kRoarFavour);
			c.chance(s, kRockOdds, kRoarFavour);
		} else if (raised || c.targetRocks) {
			c.chance(s, kRockOdds, kRoarFavour);
		} else {
			c.score[s] += kRoarDisfavour;
		}
	}
	// Stealth Rock and Toxic Spikes: a draw for +1, and on a pass a second for +1 when the AI knows Roar or
	// Whirlwind (battle-moves.md, Stealth Rock; Toxic Spikes).
	if ((m.effect == Effect::StealthRock || m.effect == Effect::ToxicSpikes) && c.chance(s, kRockOdds, 1) &&
	    std::ranges::any_of(self.moves,
	                        [](std::uint16_t k) { return k == MoveId::Roar || k == MoveId::Whirlwind; })) {
		c.chance(s, kRoarOdds, 1);
	}
	// The weather moves: -1 at low HP, else +1 with another weather up, and Hail's +2 more when the AI knows
	// Blizzard (battle-moves.md, Sunny Day; Rain Dance and Hail).
	if (const Weather w = weatherSetBy(m.effect); w != Weather::None && m.effect != Effect::Sandstorm) {
		const bool other = c.weather != Weather::None && c.weather != w;
		// Flower Gift's own +1 for Sunny Day, not added to another weather's (battle-moves-2.md, Flower Gift).
		const bool flower = w == Weather::Sun && self.ability == Ability::FlowerGift;
		const bool blizzard = w == Weather::Hail && std::ranges::contains(self.moves, raw(MoveId::Blizzard));
		c.score[s] += own < kWeatherHealthy ? -kWeatherChange
		              : other                ? kWeatherChange + (blizzard ? score::kBlizzardKnown : 0)
		              : flower               ? kWeatherChange
		                                     : 0;
	}
	// Tickle lowers Attack, then Defense; flag 2 scores it as a Defense drop (battle-moves.md, Tickle).
	const std::optional<StatChange> change =
		m.effect == Effect::Tickle ? StatChange{.stage = Defence, .amount = -1} : statChange(m);
	if (!change || change->self) {
		return {};
	}
	const int hurtTarget = theirs <= kHpHurt ? kDisfavour : 0;
	const MoveKind last = lastKind(c);
	switch (change->stage) {
	case Attack:
	case SpAttack:
		if (target.stages[change->stage] != kNeutralStage) {
			c.score[s] -= own > kHpHealthy ? 1 : kFavour;
			if (target.stages[change->stage] <= kLowStage) {
				c.chance(s, kFlag2Odds, kDisfavour);
			}
		}
		c.score[s] += hurtTarget;
		// An attack drop at a target whose last move was special, a special attack drop at one whose was physical.
		if (last == (change->stage == Attack ? MoveKind::Special : MoveKind::Physical)) {
			c.chance(s, kMainMoveOdds, kDisfavour);
		}
		break;
	case Defence:
	case SpDefence:
	case Evasion:
		if (own < kHpHurt || target.stages[change->stage] <= kLowStage) {
			c.chance(s, kFlag2Odds, kDisfavour);
		}
		c.score[s] += hurtTarget;
		break;
	case Speed:
		if (aiSpeed(c.target, c.winds[1]) > aiSpeed(c.self, c.winds[0])) {
			c.chance(s, kSpeedOdds, kFavour);
		} else {
			c.score[s] += kSlowerDrop;
		}
		break;
	case Accuracy:
		if (own < kHpHurt || theirs <= kHpHurt) {
			c.chance(s, kAccuracyOdds, -1);
		}
		if (self.stages[Accuracy] <= kLowAccuracy) {
			c.chance(s, kOwnAccuracyOdds, kDisfavour);
		}
		if (own <= kHpHurt && target.stages[Accuracy] != kNeutralStage) {
			if (own < kHpLow || theirs < kHpLow) {
				c.score[s] += kDisfavour;
			} else {
				c.chance(s, kAccuracyHurtOdds, kDisfavour);
			}
		}
		break;
	default: break;
	}
	return {};
}

// Flag 3's list of set-up effects, as runs of effect numbers (battle.md, Flag 3).
constexpr std::array<std::pair<std::uint16_t, std::uint16_t>, 26> kSetupRuns{{
	{10, 16}, {18, 24}, {30, 30}, {35, 35}, {47, 47}, {49, 56}, {58, 67}, {79, 79}, {84, 84}, {108, 109},
	{118, 118}, {156, 156}, {165, 167}, {181, 181}, {187, 187}, {192, 192}, {199, 199}, {205, 206}, {208, 208},
	{211, 211}, {213, 213}, {225, 226}, {240, 240}, {252, 252}, {258, 258}, {261, 261}}};

bool setupListed(std::uint16_t effect) {
	return std::ranges::any_of(kSetupRuns, [&](const auto &run) { return effect >= run.first && effect <= run.second; });
}

// Flag 3: on the first turn only, the set-up effects of its list (battle.md, Flag 3).
Result<void> scoreSetup(Scoring &c, std::size_t s, const Move &m) {
	if (c.turn == 0 && setupListed(m.effect)) {
		c.chance(s, kSetupOdds, kFavour);
	}
	return {};
}

// Flag 5: status moves (battle.md, The flags).
Result<void> scoreStatus(Scoring &c, std::size_t s, const Move &m) {
	// A damaging move the AI estimates at 0 counts here as a status move: Sucker Punch, Magnitude and the others
	// (battle-moves.md, Sucker Punch; Magnitude).
	if (!aiDamaging(m) || unestimated(m)) {
		c.chance(s, kStatusOdds, kFavour);
	}
	return {};
}

}  // namespace pt::sim::battle
