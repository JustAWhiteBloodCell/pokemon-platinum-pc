// Trainer AI: flag 2's blocks for single moves (battle-moves.md: Lucky Chant; Flail and Reversal; Heal Bell;
// Superpower; Facade;
// battle-moves-2.md: Miracle Eye; Foresight; Worry Seed; Mirror Move).

#include "sim/battle/ai_internal.h"

#include <algorithm>
#include <array>
#include <span>

namespace pt::sim::battle {
namespace {

// Flag 2's Lucky Chant (battle-moves.md, Lucky Chant): below 70% of its HP -1; else +1 when the target has been seen
// using a move with a high critical-hit chance; else one draw, +1 below 64. Each path ends the block.
constexpr std::uint32_t kChantLowHp = 70;
constexpr std::uint8_t kChantOdds = 64;
constexpr std::array<std::uint16_t, 3> kHighCriticalEffects{raw(Effect::HighCritical), raw(Effect::BlazeKick),
                                                            raw(Effect::CrossPoison)};
void scoreLuckyChant(Scoring &c, std::size_t s) {
	const bool seenCritical = std::ranges::any_of(c.targetSeen, [&](std::uint16_t id) {
		return id != 0 && id < c.data.moves.size() &&
		       std::ranges::contains(kHighCriticalEffects, c.data.moves[id].effect);
	});
	if (hpPercent(c.self) < kChantLowHp) {
		c.score[s] -= 1;
	} else if (seenCritical || !c.chance(s, kChantOdds, 0)) {
		c.score[s] += 1;
	}
}

// Flag 2's Miracle Eye (battle-moves-2.md, Miracle Eye): at a Dark target a draw, and past it a second for +2; at one
// with its evasion at +3 or more one draw for +2; else -2.
constexpr std::uint8_t kEyeOdds = 80, kEyeEvasion = 8;
constexpr int kEyeWorth = 2;
void scoreMiracleEye(Scoring &c, std::size_t s) {
	const bool dark = c.target.types[0] == Type::Dark || c.target.types[1] == Type::Dark;
	if (dark) {
		if (c.chance(s, kEyeOdds, 0)) {
			c.chance(s, kEyeOdds, kEyeWorth);
		}
	} else if (c.target.stages[Evasion] > kEyeEvasion) {
		c.chance(s, kEyeOdds, kEyeWorth);
	} else {
		c.score[s] -= kEyeWorth;
	}
}

// Flag 2's Foresight (battle-moves-2.md, Foresight): with the AI's own battler a Ghost type a draw, and past it a
// second for +2; else at a target with its evasion at +3 or more one draw for +2; else -2. Miracle Eye's odds.
void scoreForesight(Scoring &c, std::size_t s) {
	if (c.self.types[0] == Type::Ghost || c.self.types[1] == Type::Ghost) {
		if (c.chance(s, kEyeOdds, 0)) {
			c.chance(s, kEyeOdds, kEyeWorth);
		}
	} else if (c.target.stages[Evasion] > kEyeEvasion) {
		c.chance(s, kEyeOdds, kEyeWorth);
	} else {
		c.score[s] -= kEyeWorth;
	}
}

// Flag 2's Worry Seed (battle-moves-2.md, Worry Seed): at its own HP of 50% or more a draw for +1; then a draw for
// +1. Its +1 at a target seen using Rest is not measured: Rest leaves the target asleep, where Worry Seed is refused.
constexpr std::uint16_t kRest = 156;
constexpr std::uint32_t kWorryHighHp = 50;
constexpr std::uint8_t kWorryHighOdds = 128, kWorryOdds = 64;
Result<void> scoreWorrySeed(Scoring &c, std::size_t s) {
	if (std::ranges::contains(c.targetSeen, kRest)) {
		return std::unexpected(Error{"battle: trainer AI flag 2 with Worry Seed at a target seen using Rest is not "
		                             "measured"});
	}
	if (hpPercent(c.self) >= kWorryHighHp) {
		c.chance(s, kWorryHighOdds, 1);
	}
	c.chance(s, kWorryOdds, 1);
	return {};
}

// Flag 2's Gastro Acid (battle-moves-4.md, Gastro Acid): a draw for +1 and, past it at a target's HP of 70% or less, one for -1, then
// -1 at 50% or less and -1 at 30% or less.
constexpr std::uint8_t kAcidOdds = 64, kAcidHurtOdds = 128;
constexpr std::uint32_t kAcidHurt = 70, kAcidHalf = 50, kAcidLow = 30;
void scoreGastroAcid(Scoring &c, std::size_t s) {
	const std::uint32_t theirs = hpPercent(c.target);
	if (!c.chance(s, kAcidOdds, 1) || theirs > kAcidHurt) {
		return;
	}
	c.chance(s, kAcidHurtOdds, -1);
	c.score[s] -= (theirs <= kAcidHalf ? 1 : 0) + (theirs <= kAcidLow ? 1 : 0);
}

// Flag 2's Snatch (battle-moves-4.md, Snatch): on its battler's first turn a draw for +2; else a draw to go on, then by the order and
// both HP, a target seen healing itself among these, and last a draw for -2.
constexpr std::uint8_t kSnatchOdds = 150, kSnatchOnOdds = 30, kSnatchWholeOdds = 60, kSnatchLowOdds = 230, kSnatchLeaveOdds = 30;
constexpr int kSnatchWorth = 2, kSnatchLeave = -2;
constexpr std::uint32_t kSnatchOwnHp = 100, kSnatchTheirHp = 70, kSnatchLowHp = 25;
void scoreSnatch(Scoring &c, std::size_t s) {
	if (c.selfTurnsIn == 0) {
		c.chance(s, kSnatchOdds, kSnatchWorth);
		return;
	}
	if (!c.chance(s, kSnatchOnOdds, 0)) {
		return;
	}
	const std::uint32_t theirs = hpPercent(c.target);
	if (!targetFirst(c, 1)) {
		if (hpPercent(c.self) == kSnatchOwnHp && theirs >= kSnatchTheirHp && !c.chance(s, kSnatchWholeOdds, 0)) {
			return;
		}
	} else if (theirs <= kSnatchLowHp) {
		const bool heals = std::ranges::any_of(c.targetSeen, [&](std::uint16_t id) {
			return id != 0 && id < c.data.moves.size() &&
			       (c.data.moves[id].effect == Effect::Recover || c.data.moves[id].effect == Effect::DefenseCurl);
		});
		if (heals) {
			c.chance(s, kSnatchOdds, kSnatchWorth);
			return;
		}
		if (c.chance(s, kSnatchLowOdds, 1)) {
			return;
		}
	}
	c.chance(s, kSnatchLeaveOdds, kSnatchLeave);
}

// Flag 2's Psycho Shift (battle-moves-4.md, Psycho Shift): -10 again with no status of its own; else a draw, and past it +1 at a
// target's HP of 30% or more.
constexpr std::uint8_t kShiftOdds = 128;
constexpr std::uint32_t kShiftHp = 30;
void scorePsychoShift(Scoring &c, std::size_t s) {
	if (c.self.status == 0) {
		c.score[s] += score::kUseless;
	} else if (c.chance(s, kShiftOdds, 0) && hpPercent(c.target) >= kShiftHp) {
		c.score[s] += 1;
	}
}

// Flag 2's Flail and Reversal (battle-moves.md, Flail and Reversal), by its own HP's whole percent: with the target
// first, above 60% -1, above 40% nothing, else a draw for +1; else above 33% -1, above 20% nothing, else that draw,
// with +1 before it below 8%.
struct FlailBands {
	std::uint32_t worse, even, sure;  // -1 above `worse`; nothing above `even`; +1 below `sure`, then the draw
};
constexpr FlailBands kFlailFirst{60, 40, 0}, kFlailSecond{33, 20, 8};
constexpr std::uint8_t kFlailOdds = 100;
void scoreFlail(Scoring &c, std::size_t s) {
	const FlailBands &bands = targetFirst(c, 1) ? kFlailFirst : kFlailSecond;
	const std::uint32_t own = hpPercent(c.self);
	if (own > bands.worse) {
		c.score[s] -= 1;
		return;
	}
	if (own > bands.even) {
		return;
	}
	if (own < bands.sure) {
		c.score[s] += 1;
	}
	c.chance(s, kFlailOdds, 1);
}

// Flag 2's Metal Burst (battle-moves-2.md, Metal Burst): -1 at a target asleep, infatuated, confused or seen using a
// move that goes last; else at its own HP of 30% or less a draw at 10 for -1, at 50% or less one at 100 for -1; a draw
// at 192 for +1. At a Taunted target two more draws at 100 for +1 each, one if its last move had no power.
constexpr std::array<std::uint16_t, 3> kGoesLast{raw(Effect::Revenge), 170,  // 170: Focus Punch's
                                                 raw(Effect::VitalThrow)};
constexpr std::uint32_t kBurstLow = 30, kBurstHurt = 50;
constexpr std::uint8_t kBurstLowOdds = 10, kBurstOdds = 100, kBurstTry = 192;
Result<void> scoreMetalBurst(Scoring &c, std::size_t s) {
	const Battler &t = c.target;
	const bool late = std::ranges::any_of(c.targetSeen, [&](std::uint16_t id) {
		return id != 0 && id < c.data.moves.size() && std::ranges::contains(kGoesLast, c.data.moves[id].effect);
	});
	if ((t.status & kSleepBits) != 0 || (t.condition & (kInfatuation | kConfusionTurns)) != 0 || late) {
		c.score[s] -= 1;
		return {};
	}
	const std::uint32_t own = hpPercent(c.self);
	if (own <= kBurstLow) {
		c.chance(s, kBurstLowOdds, -1);
	}
	if (own <= kBurstHurt) {
		c.chance(s, kBurstOdds, -1);
	}
	c.chance(s, kBurstTry, 1);
	if (c.targetTaunted) {
		if (c.targetLast < c.data.moves.size() && c.data.moves[c.targetLast].power != 0) {
			c.chance(s, kBurstOdds, 1);
		}
		c.chance(s, kBurstOdds, 1);
	}
	return {};
}

// Flag 2's Dream Eater (battle-moves-2.md, Dream Eater): nothing at a target that resists it; -1 at a target that is
// awake (`guess`); else a draw for +3.
constexpr std::uint8_t kDreamOdds = 51;
constexpr int kDreamFavour = 3;
void scoreDreamEater(Scoring &c, std::size_t s, const Move &m) {
	if (boostedScore(c, m) <= kHalfScore) {
		return;
	}
	if ((c.target.status & kSleepBits) == 0) {
		c.score[s] -= 1;
	} else {
		c.chance(s, kDreamOdds, kDreamFavour);
	}
}

// Mirror Move (battle-moves.md, Mirror Move): the target's last move in the list, or not.
constexpr std::array<std::uint16_t, 47> kMirrorWanted{
	12,  28,  32,  47,  63,  77,  79,  86,  90,  92,  95,  103, 108, 109, 137, 142, 147, 168, 177, 178, 184, 186, 207, 213,
	223, 238, 245, 247, 259, 260, 271, 276, 285, 313, 319, 320, 325, 329, 343, 375, 384, 385, 389, 391, 415, 445, 464};
constexpr std::uint8_t kMirrorWantedOdds = 128, kMirrorOtherOdds = 80;
constexpr int kMirrorFavour = 2;
void scoreMirrorMove(Scoring &c, std::size_t s) {
	const bool wanted = std::ranges::contains(kMirrorWanted, c.targetLast);
	if (wanted && !targetFirst(c, 1)) {
		c.chance(s, kMirrorWantedOdds, kMirrorFavour);
	} else if (!wanted) {
		c.chance(s, kMirrorOtherOdds, -1);
	}
}

// Thunder Wave and the like (battle.md, Sleep and Thunder Wave): a draw in favour at a target that is the faster.
constexpr std::uint8_t kParalyseOdds = 20;
constexpr int kParalyseFavour = 3;  // the amount a guess: more than a plain hit's score
void scoreParalyse(Scoring &c, std::size_t s) {
	if (targetFirst(c, 1)) {
		c.chance(s, kParalyseOdds, kParalyseFavour);
	}
}

// Substitute (battle-moves-3.md, Substitute): a draw for -1 at each step its own HP is down; then, when the AI moves first,
// a draw for +1 at a target whose last move gives what the target itself has not.
constexpr std::uint16_t kFocusPunchMove = 264;
constexpr std::uint8_t kPunchOdds = 96, kDollOdds = 100;
constexpr std::array<std::uint32_t, 3> kDollSteps{90, 70, 50};
constexpr std::array kGivesStatus{Effect::PutToSleep, Effect::Toxic, Effect::Poison, Effect::Paralyse, Effect::WillOWisp};
void scoreSubstitute(Scoring &c, std::size_t s) {
	if (std::ranges::contains(c.self.moves, kFocusPunchMove)) {
		c.chance(s, kPunchOdds, 1);
	}
	const std::uint32_t own = hpPercent(c.self);
	for (const std::uint32_t step : kDollSteps) {
		if (own <= step) {
			c.chance(s, kDollOdds, -1);
		}
	}
	if (targetFirst(c, 1) || c.targetLast == 0 || c.targetLast >= c.data.moves.size()) {
		return;
	}
	const auto last = static_cast<Effect>(c.data.moves[c.targetLast].effect);
	const bool wanted = (std::ranges::contains(kGivesStatus, last) && c.target.status == 0) ||
	                    (last == Effect::Confuse && (c.target.condition & kConfusionTurns) == 0) ||
	                    (last == Effect::LeechSeed && (c.target.moveEffects & kSeeded) == 0);
	if (wanted) {
		c.chance(s, kDollOdds, 1);
	}
}

// Heal Bell (battle-moves.md, Heal Bell): -5 when neither the AI's battler nor its party has a status. No draw.
constexpr int kHealBellNoneCured = -5;
Result<void> scoreHealBell(Scoring &c, std::size_t s) {
	if (c.partner != nullptr || c.targetPartner != nullptr) {
		return std::unexpected(Error{
			"battle: the trainer AI with Heal Bell under flag 2 in a double battle is not measured"});
	}
	const bool ill = c.self.status != 0 ||
	                 std::ranges::any_of(c.selfBench, [](const Battler &b) { return b.status != 0; });
	if (!ill) {
		c.score[s] += kHealBellNoneCured;
	}
	return {};
}

// Flag 2's Superpower (battle-moves-2.md, Superpower): -1 at a target that resists it, with the AI's attack lowered, at 60%
// or more of its own HP when the target moves first, or above 40% when it does not. At equal speeds the order test draws
// once and reads the AI first.
constexpr std::uint32_t kPowerFirstHp = 60, kPowerSecondHp = 40;
constexpr int kPowerChange = -1;
void scoreSuperpower(Scoring &c, std::size_t s, const Move &m) {
	if (boostedScore(c, m) <= kHalfScore || c.self.stages[Attack] < kNeutralStage) {
		c.score[s] += kPowerChange;
		return;
	}
	const auto targetSpeed = aiSpeed(c.target, c.winds[1]), selfSpeed = aiSpeed(c.self, c.winds[0]);
	if (targetSpeed == selfSpeed) {
		c.rng.next();
	}
	const std::uint32_t own = hpPercent(c.self);
	if (targetSpeed > selfSpeed ? own >= kPowerFirstHp : own > kPowerSecondHp) {
		c.score[s] += kPowerChange;
	}
}

// Flag 2's Facade (battle-moves-2.md, Facade): +1 at a target that is poisoned, burned or paralysed; the AI's own status is
// not read.
constexpr int kFacadeFavour = 1;
void scoreFacade(Scoring &c, std::size_t s) {
	c.score[s] += (c.target.status & kFacadeStatuses) != 0 ? kFacadeFavour : 0;
}

// Flag 2's Heal Block (battle-moves-2.md, Heal Block): at a target seen using a move that heals, or with Aqua Ring or roots,
// or with the AI seeded, a draw at 25 for +1; else a draw at 96 first, which ends the block if it is not below.
constexpr std::uint8_t kBlockFirstOdds = 96, kBlockOdds = 25;
constexpr std::array<std::uint16_t, 13> kHealingEffects{3, 8, 32, 37, 84, 132, 157, 162, 181, 214, 220, 251, 270};
void scoreHealBlock(Scoring &c, std::size_t s) {
	const bool seen = std::ranges::any_of(c.targetSeen, [&](std::uint16_t id) {
		return id != 0 && id < c.data.moves.size() && std::ranges::contains(kHealingEffects, c.data.moves[id].effect);
	});
	const bool heals = seen || (c.target.moveEffects & (kAquaRing | kRooted)) != 0 || (c.self.moveEffects & kSeeded) != 0;
	if (!heals && (c.rng.next() & 0xFF) >= kBlockFirstOdds) {
		return;
	}
	c.chance(s, kBlockOdds, 1);
}

constexpr int kTrickIdle = 3;

// battle-moves-4.md, What the trainers past the League choose.
// Destiny Bond: -1; then with the AI first a draw for a rise at each of three shares of its own HP.
struct BondStep {
	std::uint32_t hp;
	std::uint8_t odds;
	int change;
};
constexpr std::array<BondStep, 3> kBondSteps{{{70, 128, 1}, {50, 128, 1}, {30, 100, 2}}};
void scoreDestinyBond(Scoring &c, std::size_t s) {
	c.score[s] -= 1;
	if (targetFirst(c, 1)) {
		return;
	}
	for (const BondStep &step : kBondSteps) {
		if (hpPercent(c.self) > step.hp) {
			return;
		}
		c.chance(s, step.odds, step.change);
	}
}

// Encore: with the AI first, a draw for +3 at a target whose last move is worth holding it to, else -2; a target under
// Disable has the draw in any order.
constexpr std::uint8_t kEncoreOdds = 30;
constexpr int kEncoreFavour = 3, kEncoreIdle = -2;
constexpr std::array<std::uint16_t, 81> kEncoreWorth{
	8,   10,  11,  12,  13,  25,  28,  30,  33,  35,  37,  40,  49,  50,  54,  66,  67,  84,  85,  90,  93,
	94,  102, 106, 107, 111, 113, 114, 115, 116, 118, 120, 124, 136, 137, 142, 143, 148, 158, 160, 161, 162,
	164, 165, 167, 172, 174, 177, 178, 181, 184, 188, 191, 192, 193, 194, 199, 201, 210, 212, 213, 215, 216,
	220, 222, 223, 225, 226, 233, 234, 236, 238, 239, 240, 243, 244, 247, 250, 251, 252, 259};
void scoreEncore(Scoring &c, std::size_t s) {
	const bool worth = !c.targetDisabled && !targetFirst(c, 1) && c.targetLast < c.data.moves.size() &&
	                   std::ranges::contains(kEncoreWorth, c.data.moves[c.targetLast].effect);
	if (c.targetDisabled || worth) {
		c.chance(s, kEncoreOdds, kEncoreFavour);
	} else {
		c.score[s] += kEncoreIdle;
	}
}

// Magnet Rise: at half its HP or more, +1 at a target that uses or is of Ground, else a draw for it.
constexpr std::uint32_t kRiseHp = 50;
constexpr std::uint8_t kRiseOdds = 128;
constexpr std::array<std::uint16_t, 3> kGroundMoves{89, 90, 414};  // Earthquake, Fissure, Earth Power
void scoreMagnetRise(Scoring &c, std::size_t s) {
	if (hpPercent(c.self) < kRiseHp) {
		return;
	}
	const bool seen = std::ranges::any_of(c.targetSeen, [](std::uint16_t id) { return std::ranges::contains(kGroundMoves, id); });
	c.score[s] += seen ? 1 : 0;
	if (std::ranges::contains(c.target.types, raw(Type::Ground))) {
		c.score[s] += 1;
	} else {
		c.chance(s, kRiseOdds, 1);
	}
}

// Eruption and Water Spout: -1 at a target they hurt half or less, and at one with little HP by who moves first.
constexpr std::uint32_t kSpoutSlowHp = 70, kSpoutFastHp = 50;
void scoreSpout(Scoring &c, std::size_t s, const Move &m) {
	if (boostedScore(c, m) <= kHalfScore || hpPercent(c.target) <= (targetFirst(c, 1) ? kSpoutSlowHp : kSpoutFastHp)) {
		c.score[s] -= 1;
	}
}

// Haze: a draw for -3 when it would undo much for the AI, then one for +3 when it would undo much against it, else for -1.
constexpr std::uint8_t kHazeHigh = 9, kHazeLow = 3, kHazeOdds = 50;
constexpr int kHazeSwing = 3;
void scoreHaze(Scoring &c, std::size_t s) {
	const auto any = [](const Battler &b, auto test) { return std::ranges::any_of(std::span(b.stages).subspan(Attack), test); };
	const auto high = [](std::uint8_t k) { return k >= kHazeHigh; };
	const auto low = [](std::uint8_t k) { return k <= kHazeLow; };
	if (any(c.self, high) || any(c.target, low)) {
		c.chance(s, kHazeOdds, -kHazeSwing);
	}
	if (any(c.self, low) || any(c.target, high)) {
		c.chance(s, kHazeOdds, kHazeSwing);
	} else {
		c.chance(s, kHazeOdds, -1);
	}
}

constexpr int kThiefIdle = -2;

}  // namespace

Result<void> scoreMoveBlocks(Scoring &c, std::size_t s, const Move &m) {
	if (m.effect == Effect::DreamEater) {
		scoreDreamEater(c, s, m);
	}
	if (m.effect == Effect::HealBlock) {
		scoreHealBlock(c, s);
	}
	if (m.effect == Effect::Trick) {
		// battle-moves-2.md, Trick and Switcheroo: the items worth handing over are none that the engine plays.
		c.score[s] -= kTrickIdle;
	}
	if (m.effect == Effect::Superpower) {
		scoreSuperpower(c, s, m);
	}
	if (m.effect == Effect::Facade) {
		scoreFacade(c, s);
	}
	if (m.effect == Effect::Paralyse) {
		scoreParalyse(c, s);
	}
	if (m.effect == Effect::Substitute) {
		scoreSubstitute(c, s);
	}
	if (m.effect == Effect::MirrorMove) {
		scoreMirrorMove(c, s);
	}
	if (m.effect == Effect::HealBell) {
		return scoreHealBell(c, s);
	}
	if (m.effect == Effect::LuckyChant) {
		scoreLuckyChant(c, s);
	}
	if (m.effect == Effect::MiracleEye) {
		scoreMiracleEye(c, s);
	}
	if (m.effect == Effect::MetalBurst) {
		return scoreMetalBurst(c, s);
	}
	if (m.effect == Effect::Flail) {
		scoreFlail(c, s);
	}
	if (m.effect == Effect::Foresight) {
		scoreForesight(c, s);
	}
	if (m.effect == Effect::GastroAcid) {
		scoreGastroAcid(c, s);
	}
	if (m.effect == Effect::Snatch) {
		scoreSnatch(c, s);
	}
	if (m.effect == Effect::PsychoShift) {
		scorePsychoShift(c, s);
	}
	if (m.effect == Effect::DestinyBond) {
		scoreDestinyBond(c, s);
	}
	if (m.effect == Effect::Encore) {
		scoreEncore(c, s);
	}
	if (m.effect == Effect::MagnetRise) {
		scoreMagnetRise(c, s);
	}
	if (m.effect == Effect::Spout) {
		scoreSpout(c, s, m);
	}
	if (m.effect == Effect::Haze) {
		scoreHaze(c, s);
	}
	if (m.effect == Effect::Thief) {
		c.score[s] += kThiefIdle;
	}
	if (m.effect == Effect::WorrySeed) {
		return scoreWorrySeed(c, s);
	}
	return {};
}

}  // namespace pt::sim::battle
