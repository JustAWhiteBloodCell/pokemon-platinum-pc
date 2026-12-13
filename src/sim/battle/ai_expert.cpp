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

// Brick Break's term at a target side with Reflect or Light Screen up (battle-moves.md, Brick Break).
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

// Flag 2's change to a drain move the target resists (battle.md, Absorb).
constexpr int kResistedDrain = -3;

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
// Pursuit (battle-moves.md, Pursuit): the draw's odds and change, and the move a target may flee with.
constexpr std::uint8_t kPursuitOdds = 128;
constexpr int kPursuitFavour = 1;
constexpr std::uint8_t kMainMoveOdds = 128;  // flag 2's attack drops at the target's last move's class
constexpr std::uint16_t kUTurnMove = 369;
// Flag 2's raises (battle-moves.md, Flag 2's raises): the stage each raises, and the odds of its middle-HP draw.
struct Raise {
	Effect effect;
	Stage stage;
	std::uint8_t middleOdds;
};
constexpr std::array kRaises{Raise{Effect::RaiseAttack, Attack, 40}, Raise{Effect::RaiseSpAttack, SpAttack, 70}};
constexpr std::uint8_t kRaiseHighStage = 9, kRaiseHighOdds = 100, kRaiseFullOdds = 128;
constexpr int kRaiseHigh = -1, kRaiseFull = 2, kRaiseLow = -2;
constexpr std::uint32_t kRaiseFullHp = 100, kRaiseHealthyHp = 70, kRaiseWeakHp = 40;
// Defence raises: past the stage step, a draw at its HP from 70% to go on; then by the target's last move.
constexpr std::uint8_t kGuardHealthyOdds = 200, kGuardLastOdds = 60;
// Agility: a draw for +3 when the target is the faster, else -3.
constexpr std::uint8_t kAgilityOdds = 70;
constexpr int kAgilityChange = 3;
// Reflect: -2 below half its own HP; a draw for +1 at 90% or more; a draw for +1 when the target's last move was
// physical.
constexpr std::uint32_t kReflectLowHp = 50, kReflectHighHp = 90;
constexpr std::uint8_t kReflectHighOdds = 128, kReflectPhysicalOdds = 64;
// Revenge and Avalanche (battle-moves.md, Revenge and Avalanche): -2 at a target asleep, infatuated or confused;
// else a draw, +2 at 180 or more, else -2.
constexpr std::uint8_t kRevengeOdds = 180;
constexpr std::uint32_t kRevengeCondition = kInfatuation | kConfusionTurns;
// Protect and Detect (battle-moves.md, Protect and Detect, The trainer's AI).
constexpr std::array<std::uint16_t, 2> kProtectBreakers{364, 467};  // Feint, Shadow Force
// The marks that make a side worth stalling against: bad poison in the status word; Curse and infatuation in the
// condition word; in the move-effect word, Leech Seed, Yawn's count and 0x20; the AI's own 0x18 in that word.
constexpr std::uint32_t kStallStatus = kBadlyPoisoned, kStallCondition = kCursed | kInfatuation,
                        kStallMoveEffects = 0x20 | kSeeded | kDrowsy, kStallOwn = 0x18;
constexpr std::array<std::uint16_t, 2> kStallKnown{32, 156};  // a target knowing these effects: Recover, Defense Curl
constexpr std::uint8_t kProtectBreakerOdds = 128, kProtectStallOdds = 85, kProtectPenaltyOdds = 128;
// Fake Out and Imprison (battle-moves.md, Flag 2's simple blocks): Fake Out's +2; Imprison's draw for +2 on the turn
// the AI's battler is past its first.
constexpr int kFakeOutFavour = 2, kImprisonFavour = 2;
constexpr std::uint8_t kImprisonOdds = 100;
// Poison Powder (the same): -1 at the AI's own HP below half, or the target's at half or less.
constexpr std::uint32_t kPoisonHp = 50;
constexpr int kPoisonChange = -1;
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

// The chance steps' thresholds (battle.md, Flag 2; Flag 3; Flag 5; Flag 7; Flag 10): a step passes when the draw's low
// byte is at least it.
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

// Flag 1: a knock-out gains, a weaker move loses (battle.md, Flag 1).
Result<void> scoreAttack(Scoring &c, std::size_t s, const Move &m) {
	if (!aiDamaging(m)) {
		if (moveScore(m, c.target, c.data) == kFourTimesScore) {
			return fail("battle: trainer AI flag 1 with a status move of a four-times effective type is not measured");
		}
		return {};
	}
	if (m.effect == Effect::Selfdestruct) {
		return fail("battle: trainer AI flag 1 with Self-Destruct is not measured");
	}
	if (c.estimated[s] >= c.target.hp) {
		c.score[s] += m.effect == Effect::PriorityDamage ? score::kQuickKnockOut : score::kKnockOut;
	} else if (c.estimated[s] != 0 && c.estimated[s] < c.best) {
		// -1 for a weaker move, not for one estimated at 0 (battle-moves.md, Magnitude).
		c.score[s] += score::kWeaker;
	} else if (moveScore(m, c.target, c.data) == kFourTimesScore) {
		return fail("battle: trainer AI flag 1 with a four-times effective move short of a knock-out is not measured");
	}
	return {};
}

// Flag 2's Wring Out (battle-moves.md, Wring Out): -1 at a target it does not hurt fully, or below half HP;
// at full HP +1 with the target faster, else +2, then a draw for +1; above 85% a draw for +1. Equal speeds
// at full HP are refused: the game's turn-order test draws on a tie.
Result<void> scoreWringOut(Scoring &c, std::size_t s, const Move &m) {
	const std::uint32_t theirs = hpPercent(c.target);
	if (moveScore(m, c.target, c.data) <= kHalfScore || theirs < kWringLow) {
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
// (battle.md, Absorb).
// The class of the target's last used move; move 0's record, for none, reads as physical (battle.md, The last
// move's class).
MoveKind lastKind(const Scoring &c) {
	return c.targetLast != 0 && c.targetLast < c.data.moves.size()
	           ? static_cast<MoveKind>(c.data.moves[c.targetLast].kind)
	           : MoveKind::Physical;
}

// A battler with one of the stalling marks (kStallStatus).
bool stalled(const Battler &b) {
	return (b.status & kStallStatus) != 0 || (b.condition & kStallCondition) != 0 ||
	       (b.moveEffects & kStallMoveEffects) != 0;
}

// Flag 2's Protect and Detect (battle-moves.md, Protect and Detect, The trainer's AI).
Result<void> scoreProtect(Scoring &c, std::size_t s) {
	if (c.partner != nullptr || c.targetPartner != nullptr) {
		return fail("battle: trainer AI flag 2 with Protect in a double battle is not measured");
	}
	// The target's moves are those the AI has seen it use (battle.md, The AI's seen moves).
	if (std::ranges::any_of(c.targetSeen, [](std::uint16_t id) { return std::ranges::contains(kProtectBreakers, id); })) {
		c.chance(s, kProtectBreakerOdds, kDisfavour);
	}
	const bool targetStalls = std::ranges::any_of(c.targetSeen, [&](std::uint16_t id) {
		return id != 0 && id < c.data.moves.size() && std::ranges::contains(kStallKnown, c.data.moves[id].effect);
	});
	const bool chained = std::ranges::any_of(kProtectChain, [&](MoveId id) { return raw(id) == c.selfUsed; });
	const std::uint8_t chain = chained ? c.selfProtects : 0;
	if (chain > 1) {
		c.score[s] += kDisfavour;
		return {};
	}
	if (stalled(c.self) || targetStalls) {
		if ((c.self.moveEffects & kStallOwn) == 0) {
			c.score[s] += kDisfavour;
		}
		return {};
	}
	if (stalled(c.target) || (c.self.moveEffects & kStallOwn) != 0 || !c.chance(s, kProtectStallOdds, 0)) {
		c.score[s] += kFavour;
	}
	c.chance(s, kProtectPenaltyOdds, -1);
	if (chain != 0) {
		c.score[s] -= 1;
		c.chance(s, kProtectPenaltyOdds, -1);
	}
	return {};
}

// Flag 2's Defence raises (battle-moves.md, Flag 2's raises).
void scoreGuard(Scoring &c, std::size_t s, std::uint32_t own) {
	if (c.self.stages[Defence] >= kRaiseHighStage) {
		c.chance(s, kRaiseHighOdds, kRaiseHigh);
	} else if (own == kRaiseFullHp) {
		c.chance(s, kRaiseFullOdds, kRaiseFull);
	}
	if (own >= kRaiseHealthyHp && !c.chance(s, kGuardHealthyOdds, 0)) {
		return;
	}
	if (own < kRaiseWeakHp) {
		c.score[s] += kRaiseLow;
		return;
	}
	const bool known = c.targetLast != 0 && c.targetLast < c.data.moves.size();
	if (!known || c.data.moves[c.targetLast].power == 0) {
		c.chance(s, kGuardLastOdds, kRaiseLow);
	} else if (lastKind(c) == MoveKind::Special) {
		c.score[s] += kRaiseLow;
	} else if (c.chance(s, kGuardLastOdds, 0)) {
		c.chance(s, kGuardLastOdds, kRaiseLow);
	}
}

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
	if (m.effect == Effect::Drain && moveScore(m, target, c.data) <= kHalfScore) {
		c.chance(s, kFlag2Odds, kResistedDrain);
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
	// Fling with nothing to throw (battle-moves.md, Fling): -1 at a target it does not hurt fully, else -2.
	// Recycle (battle-moves.md, Recycle): a draw for +1 with one of three items used up, else -2.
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
		if (moveScore(m, target, c.data) <= kHalfScore) {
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
	if (m.effect == Effect::Recover) {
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
		if (moveScore(m, target, c.data) <= kHalfScore) {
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
		if (moveScore(m, target, c.data) <= kHalfScore) {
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
	const auto *raise = std::ranges::find_if(kRaises, [&](const Raise &r) { return m.effect == r.effect; });
	if (raise != kRaises.end()) {
		if (self.stages[raise->stage] >= kRaiseHighStage) {
			c.chance(s, kRaiseHighOdds, kRaiseHigh);
		} else if (own == kRaiseFullHp) {
			c.chance(s, kRaiseFullOdds, kRaiseFull);
		}
		if (own < kRaiseWeakHp) {
			c.score[s] += kRaiseLow;
		} else if (own <= kRaiseHealthyHp) {
			c.chance(s, raise->middleOdds, kRaiseLow);
		}
	}
	if (m.effect == Effect::RaiseDefence || m.effect == Effect::SharplyRaiseDefence) {
		scoreGuard(c, s, own);
	}
	if (m.effect == Effect::SharplyRaiseSpeed) {
		// The order test draws once at equal speeds and never reads the target first (battle-moves.md, Recharge).
		const auto targetSpeed = aiSpeed(target, c.winds[1]), selfSpeed = aiSpeed(self, c.winds[0]);
		if (targetSpeed == selfSpeed) {
			c.rng.next();
		}
		if (targetSpeed > selfSpeed) {
			c.chance(s, kAgilityOdds, kAgilityChange);
		} else {
			c.score[s] -= kAgilityChange;
		}
	}
	if (m.effect == Effect::Reflect) {
		if (own < kReflectLowHp) {
			c.score[s] += kDisfavour;
		} else {
			if (own >= kReflectHighHp) {
				c.chance(s, kReflectHighOdds, 1);
			}
			if (lastKind(c) == MoveKind::Physical) {
				c.chance(s, kReflectPhysicalOdds, 1);
			}
		}
	}
	if (m.effect == Effect::Protect) {
		if (auto r = scoreProtect(c, s); !r) {
			return r;
		}
	}
	if (m.effect == Effect::Revenge) {
		if ((target.status & kSleepBits) != 0 || (target.condition & kRevengeCondition) != 0) {
			c.score[s] += kDisfavour;
		} else if (!c.chance(s, kRevengeOdds, kFavour)) {
			c.score[s] += kDisfavour;
		}
	}
	if (m.effect == Effect::FakeOut) {
		c.score[s] += kFakeOutFavour;
	}
	// Imprison: on the AI's battler's first turn in, nothing; past it, a draw for +2.
	if (m.effect == Effect::Imprison && c.settled) {
		c.chance(s, kImprisonOdds, kImprisonFavour);
	}
	if (m.effect == Effect::Poison && (own < kPoisonHp || theirs <= kPoisonHp)) {
		c.score[s] += kPoisonChange;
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
		if (moveScore(m, target, c.data) <= kHalfScore) {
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
		if (moveScore(m, target, c.data) <= kHalfScore) {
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
		c.score[s] += moveScore(m, target, c.data) <= kHalfScore ? kFlingResisted : kDisfavour;
	}
	if (m.effect == Effect::Brine) {
		if (moveScore(m, target, c.data) <= kHalfScore) {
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
		const bool blizzard = w == Weather::Hail && std::ranges::contains(self.moves, raw(MoveId::Blizzard));
		c.score[s] += own < kWeatherHealthy ? -kWeatherChange
		              : other                ? kWeatherChange + (blizzard ? score::kBlizzardKnown : 0)
		                                     : 0;
	}
	const auto change = statChange(m);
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

// Flag 3: on the first turn only, the set-up effects of its list (battle.md, Flag 3).
Result<void> scoreSetup(Scoring &c, std::size_t s, const Move &m) {
	if (c.turn == 0 && (statChange(m) || m.effect == Effect::Confuse || m.effect == Effect::Paralyse)) {
		c.chance(s, kSetupOdds, kFavour);
	}
	return {};
}

// Flag 5: status moves (battle.md, Flag 5).
Result<void> scoreStatus(Scoring &c, std::size_t s, const Move &m) {
	if (!aiDamaging(m)) {
		c.chance(s, kStatusOdds, kFavour);
	}
	return {};
}

}  // namespace pt::sim::battle
