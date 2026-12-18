// Trainer AI: flag 2's blocks for raises, protection, charging and turn order (battle-moves.md: Flag 2's raises;
// Protect and Detect; Dig; Payback; Revenge and Avalanche; Flag 2's simple blocks).

#include "sim/battle/ai_internal.h"

#include <algorithm>
#include <array>
#include <format>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

constexpr std::uint16_t kPowerHerb = 271;
// The recoil moves flag 2 shares one block for (battle-moves.md, Flare Blitz and Head Smash); Volt Tackle's is not
// played.
constexpr std::array kRecoilEffects{Effect::Recoil, Effect::RecoilThird, Effect::FlareBlitz, Effect::HeadSmash};
// Flag 2's raises (battle-moves.md, Flag 2's raises): the stage each raises, and the odds of its middle-HP draw.
struct Raise {
	Effect effect;
	Stage stage;
	std::uint8_t middleOdds;
};
constexpr std::array kRaises{Raise{Effect::RaiseAttack, Attack, 40}, Raise{Effect::SharplyRaiseAttack, Attack, 40},
                             Raise{Effect::RaiseSpAttack, SpAttack, 70}};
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
// Dig and Bounce (battle-moves.md, Dig): -1 at a target seen using Protect; +1 when the move hurts it half or less;
// else a draw for +1 at 80, reached at once at a target badly poisoned, cursed or seeded, else only with the AI
// moving first and the target's last move not Lock-On.
constexpr std::uint8_t kChargeOdds = 80;
constexpr std::uint16_t kLockOnEffect = 94;
// Payback (battle-moves.md, Payback): -1 when the move hurts the target half or less; nothing with the AI moving
// first or below 30% of its HP; else a draw for +1 at 64.
constexpr std::uint32_t kPaybackLowHp = 30;
// Assurance (battle-moves.md, Assurance): -1 at a target it does not hit fully; else, past the order test, a
// draw at 128 that leads to a second for +1 (one draw alone with Rough Skin).
constexpr std::uint8_t kAssuranceOdds = 128;
constexpr std::uint8_t kPaybackOdds = 64;
// Disable (battle-moves.md, Disable): with the AI first, a draw for -1 at a target whose last move has no power,
// else +1.
constexpr std::uint8_t kDisableOdds = 100;
// Super Fang (battle-moves.md, Super Fang): -1 at a target at half its HP or less; else a draw for +1 at a target
// badly poisoned, cursed, infatuated or with the unnamed move-effect bit 0x20, which is not measured.
constexpr std::uint32_t kFangHp = 50;
// Punishment's flag 2 bands: from this raise sum, draws for +N, ... +1 (battle-moves.md, Punishment).
constexpr std::array<std::pair<std::uint32_t, int>, 4> kPunishBands{{{7, 4}, {6, 3}, {5, 2}, {3, 1}}};
constexpr std::uint32_t kFangUnnamedEffect = 0x20;
// Aqua Ring (battle-moves.md, Aqua Ring): at its own HP 30% or more, a draw for +1.
constexpr std::uint32_t kRingHp = 30;
constexpr std::uint8_t kRingOdds = 128;
// Endeavor (battle-moves.md, Endeavor): -1 at a target below 70%; else by the AI's own HP against a line that
// depends on the order, -1 above it and +1 at or below it.
constexpr std::uint32_t kEndeavorTargetHp = 70, kEndeavorSecondHp = 50, kEndeavorFirstHp = 40;
// Curse (battle-moves.md, Curse): a Ghost's -1 at its own HP of 80% or less; another's with Defense below
// +4 a draw at 32 for +1 when it knows Gyro Ball or Trick Room, then draws at 128 for +1 while Defense is
// low.
constexpr std::uint32_t kCurseGhostHp = 80;
constexpr std::uint8_t kCurseSlowOdds = 32, kCurseOdds = 128;
constexpr std::uint8_t kCurseTopStage = 9, kCurseHighStage = 7;
// Spit Up (battle-moves.md, Stockpile, Spit Up and Swallow): with a count of 2 or more, a draw at 80 for +2.
constexpr std::uint8_t kSpitCount = 2, kSpitOdds = 80;
constexpr int kSpitFavour = 2;
// Bug Bite and Pluck (battle-moves.md, Bug Bite and Pluck): -1 at a target they hit at half or less; else on
// the AI's battler's turn of arrival a draw at 64 for +1, then a draw at 128 for +1.
constexpr std::uint8_t kBiteArrivalOdds = 64, kBiteOdds = 128;
// Snore (battle-moves.md, Snore): +2, with no draw.
constexpr int kSnoreFavour = 2;
// Pain Split (battle-moves.md, Pain Split): the same shape as Endeavor's, with its own HP lines.
constexpr std::uint32_t kPainTargetHp = 80, kPainSecondHp = 60, kPainFirstHp = 40;
// Feint (battle-moves.md, Feint): a draw at 64 to go on unless the target was seen to protect; a draw at 128 for +1
// when the AI is wearing down; then by the target's Protect uses in a row, a draw for +1 or -2.
constexpr std::uint8_t kFeintGoOdds = 64, kFeintWearOdds = 128, kFeintChainOdds = 128, kFeintSecondOdds = 192;
constexpr std::uint8_t kFeintLongChain = 3;
constexpr int kFeintLongChange = -2;
// Sucker Punch (battle-moves.md, Sucker Punch): a draw for +1 at a target it hurts more than half.
constexpr std::uint8_t kSuckerFavourOdds = 64;
// The speed-drop chances (battle-moves.md, Stat drops by chance): the moves flag 2 scores, Icy Wind, Rock Tomb and
// Mud Shot; with the target first a draw for +2 at 70, else -3.
constexpr std::array<std::uint16_t, 3> kSlowingMoves{196, 317, 341};
constexpr std::uint8_t kSlowingOdds = 70;
constexpr int kSlowingFavour = 2, kSlowingChange = -3;
// Self-Destruct and Explosion (battle-moves.md, Self-Destruct): -1 at a target's evasion up, a draw for another -1
// from +4; then by the AI's HP and the order, as scoreBlast.
constexpr std::uint8_t kBlastEvasiveStage = 10, kBlastEvasiveOdds = 128, kBlastOdds = 50, kBlastLowOdds = 128;
// kBlastLowHp: at or below it the game makes a second draw whose place is not matched (refused).
constexpr std::uint32_t kBlastHealthyHp = 80, kBlastHalfHp = 50, kBlastLowHp = 30;
constexpr int kBlastHealthy = -3;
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

// Double Team (battle-moves.md, Double Team): the draws for each mark, then the low-HP end.
constexpr std::uint32_t kEvadeFullHp = 90, kEvadePoisonHp = 50, kEvadeHealthyHp = 70, kEvadeLowHp = 40;
constexpr std::uint8_t kEvadeFullOdds = 100, kEvadeHighStage = 9, kEvadeHighOdds = 128, kEvadePoisonGate = 80,
                       kEvadePoisonOdds = 50, kEvadeMarkOdds = 70, kEvadeRootOdds = 128, kEvadeLowOdds = 70;
constexpr int kEvadeFavour = 3, kEvadeRooted = 2;
// Mean Look (battle-moves.md, Mean Look): a draw for +1 at a target with a stalling mark.
constexpr std::uint32_t kTrapStatus = kBadlyPoisoned, kTrapCondition = kCursed | kInfatuation, kTrapMoveEffects = 0x20;
constexpr std::uint8_t kTrapOdds = 128;

// Baton Pass (battle-moves.md, Baton Pass): by the AI's own highest stage among Attack, Defence, Special Attack,
// Special Defence and evasion, its HP and the turn order.
constexpr std::array kPassedStages{Attack, Defence, SpAttack, SpDefence, Evasion};
constexpr std::uint8_t kPassHighStage = 9, kPassStage = 8, kPassOdds = 80;
constexpr std::uint32_t kPassFirstHp = 70, kPassSecondHp = 60;
constexpr int kPassFavour = 2, kPassDisfavour = -2;

// Dragon Dance (battle-moves.md, Dragon Dance): with the target first a draw for +1; else, at half its HP or less, a
// draw for -1.
constexpr std::uint8_t kDanceOdds = 128, kDanceLowOdds = 70;
constexpr std::uint32_t kDanceHp = 50;
// Cross Poison (battle-moves.md, Cross Poison): at a target it is super effective on, a draw for +1; at a target it
// hits evenly, a draw that leads to a second for +1; else nothing.
constexpr std::uint8_t kCrossOdds = 128;

// The order test (command 36) with operand `first`: 1 asks whether the target moves first, 0 whether it does not
// come second. At equal speeds it draws once, and the draw's bit 0 set reads as the target first for 0, never for
// 1 (battle-moves.md, Payback).
bool targetFirst(Scoring &c, std::uint8_t first) {
	const auto targetSpeed = aiSpeed(c.target, c.winds[1]), selfSpeed = aiSpeed(c.self, c.winds[0]);
	if (targetSpeed != selfSpeed) {
		return targetSpeed > selfSpeed;
	}
	return (c.rng.next() & 1u) != 0 && first == 0;
}

// Flag 2's Lucky Chant (battle.md, Lucky Chant): below 70% of its HP -1; else +1 when the target has been seen using
// a move with a high critical-hit chance; else one draw, +1 below 64. Each path ends the block.
constexpr std::uint32_t kChantLowHp = 70;
constexpr std::uint8_t kChantOdds = 64;
constexpr std::array<std::uint16_t, 3> kHighCriticalEffects{raw(Effect::HighCritical), 200,  // 200: Blaze Kick's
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

// Flag 2's Dig and Bounce (battle-moves.md, Dig).
Result<void> scoreCharge(Scoring &c, std::size_t s, const Move &m) {
	if (c.self.item == kPowerHerb) {
		return fail("battle: trainer AI flag 2 with Dig or Bounce holding a Power Herb is not measured");
	}
	if (aiSpeed(c.target, c.winds[1]) == aiSpeed(c.self, c.winds[0])) {
		return fail("battle: trainer AI flag 2 with Dig or Bounce at equal speeds is not measured");
	}
	const auto seen = [&](std::uint16_t effect) {
		return std::ranges::any_of(c.targetSeen, [&](std::uint16_t id) {
			return id != 0 && id < c.data.moves.size() && c.data.moves[id].effect == effect;
		});
	};
	if (seen(raw(Effect::Protect))) {
		c.score[s] -= 1;
		return {};
	}
	if (boostedScore(c.self, m, c.target, c.data) <= kHalfScore) {
		c.score[s] += 1;
		return {};
	}
	const Battler &t = c.target;
	const bool wearing =
	    (t.status & kBadlyPoisoned) != 0 || (t.condition & kCursed) != 0 || (t.moveEffects & kSeeded) != 0;
	if (!wearing) {
		if (c.weather == Weather::Sand || c.weather == Weather::Hail) {
			return fail("battle: trainer AI flag 2 with Dig or Bounce in sand or hail is not measured");
		}
		const bool lockOn =
		    c.targetLast != 0 && c.targetLast < c.data.moves.size() && c.data.moves[c.targetLast].effect == kLockOnEffect;
		if (targetFirst(c, 1) || lockOn) {
			return {};
		}
	}
	c.chance(s, kChargeOdds, 1);
	return {};
}

// A battler with one of the stalling marks (kStallStatus).
bool stalled(const Battler &b) {
	return (b.status & kStallStatus) != 0 || (b.condition & kStallCondition) != 0 ||
	       (b.moveEffects & kStallMoveEffects) != 0;
}

// Flag 2's Curse (battle-moves.md, Curse).
void scoreCurse(Scoring &c, std::size_t s, std::uint32_t own) {
	const Battler &self = c.self;
	if (ghostly(self)) {
		c.score[s] += own > kCurseGhostHp ? 0 : -1;
		return;
	}
	const std::uint8_t defence = self.stages[Defence];
	if (defence > kCurseTopStage) {
		return;
	}
	const auto knows = [&](MoveId id) { return std::ranges::contains(self.moves, raw(id)); };
	if (knows(MoveId::GyroBall) || knows(MoveId::TrickRoom)) {
		c.chance(s, kCurseSlowOdds, 1);
	}
	c.chance(s, kCurseOdds, 1);
	if (defence > kCurseHighStage) {
		return;
	}
	c.chance(s, kCurseOdds, 1);
	if (defence > kNeutralStage) {
		return;
	}
	c.chance(s, kCurseOdds, 1);
}

// Flag 2's Double Team and Minimize (battle-moves.md, Double Team).
void scoreEvasion(Scoring &c, std::size_t s, std::uint32_t own, std::uint32_t theirs) {
	const Battler &self = c.self, &target = c.target;
	if (own >= kEvadeFullHp) {
		c.chance(s, kEvadeFullOdds, kEvadeFavour);
	}
	if (self.stages[Evasion] >= kEvadeHighStage) {
		c.chance(s, kEvadeHighOdds, -1);
	}
	if ((target.status & kBadlyPoisoned) != 0 && (own > kEvadePoisonHp || c.chance(s, kEvadePoisonGate, 0))) {
		c.chance(s, kEvadePoisonOdds, kEvadeFavour);
	}
	if ((target.moveEffects & kSeeded) != 0) {
		c.chance(s, kEvadeMarkOdds, kEvadeFavour);
	}
	if ((self.moveEffects & (kRooted | kAquaRing)) != 0) {
		c.chance(s, kEvadeRootOdds, kEvadeRooted);
	}
	if ((target.condition & kCursed) != 0) {
		c.chance(s, kEvadeMarkOdds, kEvadeFavour);
	}
	if (own > kEvadeHealthyHp || self.stages[Evasion] == kNeutralStage) {
		return;
	}
	if (own < kEvadeLowHp || theirs < kEvadeLowHp) {
		c.score[s] += kDisfavour;
	} else {
		c.chance(s, kEvadeLowOdds, kDisfavour);
	}
}

// Flag 2's Self-Destruct and Explosion (battle-moves.md, Self-Destruct): at 80% of its HP or more with the AI first,
// a draw for -3; else above half a draw for -1; else a draw for +1. At 30% or less it is refused.
Result<void> scoreBlast(Scoring &c, std::size_t s, std::uint32_t own) {
	if (own <= kBlastLowHp) {
		return fail("battle: trainer AI flag 2 with Self-Destruct at 30% of its HP or less is not measured");
	}
	const std::uint8_t evasion = c.target.stages[Evasion];
	if (evasion > kNeutralStage) {
		c.score[s] -= 1;
		if (evasion >= kBlastEvasiveStage) {
			c.chance(s, kBlastEvasiveOdds, -1);
		}
	}
	if (own >= kBlastHealthyHp && !targetFirst(c, 1)) {
		c.chance(s, kBlastOdds, kBlastHealthy);
	} else if (own > kBlastHalfHp) {
		c.chance(s, kBlastOdds, -1);
	} else {
		c.chance(s, kBlastLowOdds, 1);  // and at 30% or less a second draw, read but not matched
	}
	return {};
}

// Flag 2's Feint (battle-moves.md, Feint).
Result<void> scoreFeint(Scoring &c, std::size_t s) {
	const bool seenProtect = std::ranges::any_of(c.targetSeen, [&](std::uint16_t id) {
		return id != 0 && id < c.data.moves.size() && c.data.moves[id].effect == raw(Effect::Protect);
	});
	if (!seenProtect && c.chance(s, kFeintGoOdds, 0)) {
		return {};
	}
	if (stalled(c.self)) {
		c.chance(s, kFeintWearOdds, 1);
	} else if (hpPercent(c.target) != kPercent && c.target.item != 0) {
		return fail("battle: trainer AI flag 2 with Feint at a hurt target holding an item is not measured");
	}
	const bool chained = std::ranges::any_of(kProtectChain, [&](MoveId id) { return raw(id) == c.targetLast; });
	const std::uint8_t chain = chained ? c.targetProtects : 0;
	if (chain >= kFeintLongChain) {
		c.score[s] += kFeintLongChange;
	} else {
		c.chance(s, chain == 1 ? kFeintSecondOdds : kFeintChainOdds, 1);
	}
	return {};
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

// Flag 2's Defence raises, and its Sp. Def raises with `stage` Sp. Def, where a special last move draws and a
// physical one takes the -2 at once (battle-moves.md, Flag 2's raises).
void scoreGuard(Scoring &c, std::size_t s, std::uint32_t own, Stage stage) {
	if (c.self.stages[stage] >= kRaiseHighStage) {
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
	} else if (lastKind(c) == (stage == Defence ? MoveKind::Special : MoveKind::Physical)) {
		c.score[s] += kRaiseLow;
	} else if (c.chance(s, kGuardLastOdds, 0)) {
		c.chance(s, kGuardLastOdds, kRaiseLow);
	}
}


}  // namespace

// The class of the target's last used move; move 0's record, for none, reads as physical (battle.md, The last
// move's class).
MoveKind lastKind(const Scoring &c) {
	return c.targetLast != 0 && c.targetLast < c.data.moves.size()
	           ? static_cast<MoveKind>(c.data.moves[c.targetLast].kind)
	           : MoveKind::Physical;
}

// Flag 2's U-turn (battle-moves.md, U-turn): the draws' thresholds and the target's HP bands.
constexpr std::uint8_t kUTurnThreatOdds = 64, kUTurnStayOdds = 64, kUTurnHighOdds = 64, kUTurnOdds = 128;
constexpr std::uint32_t kUTurnHighHp = 70, kUTurnLowHp = 30;
constexpr int kUTurnFall = -2;
// The moves whose estimate draws (battle.md, The enemy's choice): not measured in U-turn's compare.
constexpr std::array<std::uint16_t, 2> kDrawnEstimates{149, 222};

// The AI's best estimate of `b`'s moves at the target, as U-turn's compare reads it (battle-moves.md, U-turn).
Result<std::uint16_t> bestEstimate(const Scoring &c, const Battler &b, std::uint32_t speed) {
	std::uint16_t best = 0;
	for (const std::uint16_t id : b.moves) {
		if (id == 0) {
			continue;
		}
		if (std::ranges::contains(kDrawnEstimates, id)) {
			return fail(std::format("battle: trainer AI flag 2's U-turn beside move {} is not measured", id));
		}
		auto m = moveOf(c.data, id);
		if (!m) {
			return std::unexpected(m.error());
		}
		if ((*m)->effect == Effect::GyroBall && &b != &c.self) {
			return fail("battle: trainer AI flag 2's U-turn with a reserve's Gyro Ball is not measured");
		}
		if (!aiDamaging(**m) || unestimated(**m)) {
			continue;
		}
		const Move used = sported(charged(hidden(gifted(**m, b, c.data.gifts), b), b), c.sports);
		auto d = aiEstimate(b, c.target, used, c.data, speed, c.targetSpeed, c.targetScreens, false);
		if (!d) {
			return std::unexpected(d.error());
		}
		best = std::max(best, *d);
	}
	return best;
}

// Whether the target has a move super effective on self (battle-moves.md, U-turn).
Result<bool> threatened(const Scoring &c) {
	for (const std::uint16_t id : c.target.moves) {
		if (id == 0) {
			continue;
		}
		auto m = moveOf(c.data, id);
		if (!m) {
			return std::unexpected(m.error());
		}
		if (typeScore((*m)->type, c.self.types, c.data.types, kNeutralScore) >= kDoubleScore) {
			return true;
		}
	}
	return false;
}

// Flag 2's U-turn (battle-moves.md, U-turn): -1 at a target it hurts half or less; with a member to come in, -2 by
// chance under a super-effective threat, and -2 by chance when no member is stronger; else +1s by the target's HP and
// the order.
Result<void> scoreUTurn(Scoring &c, std::size_t s, const Move &m) {
	if (c.targetPartner != nullptr) {
		return fail("battle: trainer AI flag 2's U-turn in a double battle is not measured");
	}
	if (boostedScore(c.self, m, c.target, c.data) <= kHalfScore) {
		c.score[s] -= 1;
		return {};
	}
	if (c.selfReserves == 0) {
		return {};
	}
	auto threat = threatened(c);
	if (!threat) {
		return std::unexpected(threat.error());
	}
	if (*threat) {
		c.chance(s, kUTurnThreatOdds, kUTurnFall);
	}
	auto own = bestEstimate(c, c.self, c.selfSpeed);
	if (!own) {
		return std::unexpected(own.error());
	}
	bool stronger = false;
	for (const Battler &r : c.selfBench) {
		auto theirs = bestEstimate(c, r, 0);
		if (!theirs) {
			return std::unexpected(theirs.error());
		}
		if (*theirs > *own) {
			stronger = true;
			break;
		}
	}
	if (!stronger && c.chance(s, kUTurnStayOdds, kUTurnFall)) {
		return {};
	}
	const std::uint32_t hp = hpPercent(c.target);
	if (hp > kUTurnHighHp) {
		c.chance(s, kUTurnHighOdds, 1);
		c.chance(s, kUTurnOdds, 1);
	} else if (hp > kUTurnLowHp || c.chance(s, kUTurnOdds, 0)) {
		c.chance(s, kUTurnOdds, 1);
	}
	if (!targetFirst(c, 0)) {
		c.score[s] += 1;
	} else {
		c.chance(s, kUTurnOdds, 1);
	}
	return {};
}

// Flag 2's Rest (battle-moves.md, Rest): the changes, the HP bands by who moves first, the draws' thresholds, and the
// effect that adds the tail's first draw when the target was seen using it.
constexpr int kRestFull = -8, kRestHealthy = -3, kRestWorth = 3;
constexpr std::uint32_t kRestFullHp = 100, kRestFirstHealthy = 50, kRestFirstLow = 40, kRestSecondHealthy = 70,
                        kRestSecondLow = 60;
constexpr std::uint8_t kRestFirstOdds = 70, kRestSecondOdds = 50, kRestTailOdds = 50, kRestWorthOdds = 10;
constexpr std::uint16_t kRestSeenEffect = 195;
// Flag 2's Endure: the AI's own HP band where it draws, the draw's odds, and the changes.
constexpr std::uint32_t kEndureLowHp = 4, kEndureHighHp = 35;
constexpr std::uint8_t kEndureOdds = 70;
constexpr int kEndureWorth = 1, kEndureWasted = -1;

// Flag 2's Rest (battle-moves.md, Rest): by its own HP, -8 or -3 to rest later, then a chance of +3.
Result<void> scoreRest(Scoring &c, std::size_t s) {
	const std::uint32_t own = hpPercent(c.self);
	if (!targetFirst(c, 1)) {
		if (own == kRestFullHp) {
			c.score[s] += kRestFull;
			return {};
		}
		if (own > kRestFirstHealthy) {
			c.score[s] += kRestHealthy;
			return {};
		}
		if (own >= kRestFirstLow && c.chance(s, kRestFirstOdds, kRestHealthy)) {
			return {};
		}
	} else {
		if (own > kRestSecondHealthy) {
			c.score[s] += kRestHealthy;
			return {};
		}
		if (own >= kRestSecondLow && c.chance(s, kRestSecondOdds, kRestHealthy)) {
			return {};
		}
	}
	const bool seen = std::ranges::any_of(c.targetSeen, [&](std::uint16_t id) {
		return id != 0 && id < c.data.moves.size() && c.data.moves[id].effect == kRestSeenEffect;
	});
	if (seen && !c.chance(s, kRestTailOdds, 0)) {
		return {};
	}
	c.chance(s, kRestWorthOdds, kRestWorth);
	return {};
}

Result<void> scoreExpertTurns(Scoring &c, std::size_t s, const Move &m) {
	const Battler &self = c.self, &target = c.target;
	const std::uint32_t own = hpPercent(self), theirs = hpPercent(target);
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
		scoreGuard(c, s, own, Defence);
	}
	if (m.effect == Effect::CalmMind || m.effect == Effect::SharplyRaiseSpDefence || m.effect == Effect::CosmicPower) {
		scoreGuard(c, s, own, SpDefence);
	}
	if (m.effect == Effect::DragonDance) {
		if (targetFirst(c, 1)) {
			c.chance(s, kDanceOdds, 1);
		} else if (own <= kDanceHp) {
			c.chance(s, kDanceLowOdds, -1);
		}
	}
	if (m.effect == Effect::CrossPoison) {
		const std::uint32_t effect = typeScore(m.type, target.types, c.data.types, kNeutralScore);
		if (effect >= kDoubleScore) {
			c.chance(s, kCrossOdds, 1);
		} else if (effect == kNeutralScore && c.chance(s, kCrossOdds, 0)) {
			c.chance(s, kCrossOdds, 1);
		}
	}
	if (m.effect == Effect::RaiseEvasion || m.effect == Effect::Minimize) {
		scoreEvasion(c, s, own, theirs);
	}
	if (m.effect == Effect::Curse) {
		scoreCurse(c, s, own);
	}
	if (m.effect == Effect::SpitUp && c.stockpile >= kSpitCount) {
		c.chance(s, kSpitOdds, kSpitFavour);
	}
	if (m.effect == Effect::BatonPass) {
		std::uint8_t stage = 0;
		for (const Stage st : kPassedStages) {
			stage = std::max(stage, self.stages[st]);
		}
		const bool first = targetFirst(c, 1);
		if (stage >= kPassHighStage) {
			if (own <= (first ? kPassFirstHp : kPassSecondHp)) {
				c.chance(s, kPassOdds, kPassFavour);
			}
		} else if (stage >= kPassStage) {
			if (first ? own >= kPassFirstHp : own > kPassSecondHp) {
				c.score[s] += kPassDisfavour;
			}
		} else {
			c.score[s] += kPassDisfavour;
		}
	}
	if (m.effect == Effect::MeanLook && ((target.status & kTrapStatus) != 0 ||
	                                     (target.condition & kTrapCondition) != 0 ||
	                                     (target.moveEffects & kTrapMoveEffects) != 0)) {
		c.chance(s, kTrapOdds, 1);
	}
	if (m.effect == Effect::SharplyRaiseSpeed) {
		if (targetFirst(c, 1)) {
			c.chance(s, kAgilityOdds, kAgilityChange);
		} else {
			c.score[s] -= kAgilityChange;
		}
	}
	// Reflect answers a physical last move, Light Screen a special one (battle-moves.md, Flag 2's raises)
	const bool screen = m.effect == Effect::Reflect || m.effect == Effect::LightScreen;
	if (screen) {
		const MoveKind answers = m.effect == Effect::Reflect ? MoveKind::Physical : MoveKind::Special;
		if (own < kReflectLowHp) {
			c.score[s] += kDisfavour;
		} else {
			if (own >= kReflectHighHp) {
				c.chance(s, kReflectHighOdds, 1);
			}
			if (lastKind(c) == answers) {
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
	if (m.effect == Effect::Dig || m.effect == Effect::Bounce) {
		if (auto r = scoreCharge(c, s, m); !r) {
			return r;
		}
	}
	if (m.effect == Effect::LuckyChant) {
		scoreLuckyChant(c, s);
	}
	if (m.effect == Effect::Endure) {  // battle-moves.md, Endure: a draw for +1 only between 4% and 35%
		if (own >= kEndureLowHp && own < kEndureHighHp) {
			c.chance(s, kEndureOdds, kEndureWorth);
		} else {
			c.score[s] += kEndureWasted;
		}
	}
	if (m.effect == Effect::Rest) {
		if (auto r = scoreRest(c, s); !r) {
			return r;
		}
	}
	if (m.effect == Effect::UTurn) {
		if (auto r = scoreUTurn(c, s, m); !r) {
			return r;
		}
	}
	if (m.effect == Effect::Payback) {
		if (boostedScore(c.self, m, target, c.data) <= kHalfScore) {
			c.score[s] -= 1;
		} else if (targetFirst(c, 0) && own >= kPaybackLowHp) {
			c.chance(s, kPaybackOdds, 1);
		}
	}
	if (m.effect == Effect::Assurance) {
		if (boostedScore(c.self, m, target, c.data) <= kHalfScore) {
			c.score[s] -= 1;
		} else if (targetFirst(c, 0)) {
			if (self.item != 0) {
				return fail("battle: trainer AI flag 2 with Assurance holding an item is not measured");
			}
			if (self.ability == raw(Ability::RoughSkin) || !c.chance(s, kAssuranceOdds, 0)) {
				c.chance(s, kAssuranceOdds, 1);
			}
		}
	}
	if (m.effect == Effect::Disable && !targetFirst(c, 1)) {
		const bool known = c.targetLast != 0 && c.targetLast < c.data.moves.size();
		if (!known || c.data.moves[c.targetLast].power == 0) {
			c.chance(s, kDisableOdds, -1);
		} else {
			c.score[s] += 1;
		}
	}
	if (m.effect == Effect::BugBite) {
		if (boostedScore(c.self, m, target, c.data) <= kHalfScore) {
			c.score[s] -= 1;
		} else {
			if (!c.settled) {
				c.chance(s, kBiteArrivalOdds, 1);
			}
			c.chance(s, kBiteOdds, 1);
		}
	}
	if (m.effect == Effect::Snore) {
		c.score[s] += kSnoreFavour;
	}
	if (m.effect == Effect::PainSplit) {
		if (theirs < kPainTargetHp) {
			c.score[s] -= 1;
		} else {
			const std::uint32_t line = targetFirst(c, 1) ? kPainSecondHp : kPainFirstHp;
			c.score[s] += own > line ? -1 : 1;
		}
	}
	// Punishment (battle-moves.md, Punishment): nothing at a target it is half effective at or less; else by the
	// target's raised stages, a draw at 128 for each step from the most the sum reaches down to +1.
	if (m.effect == Effect::Punishment && boostedScore(c.self, m, target, c.data) > kHalfScore) {
		const auto *band = std::ranges::find_if(kPunishBands, [&](const auto &b) { return raisedStages(target) >= b.first; });
		for (int step = band == kPunishBands.end() ? 0 : band->second; step > 0; --step) {
			c.chance(s, kHalfOdds, step);
		}
	}
	if (m.effect == Effect::SuperFang) {
		if (theirs <= kFangHp) {
			c.score[s] -= 1;
		} else if ((target.status & kBadlyPoisoned) != 0 || (target.condition & (kCursed | kInfatuation)) != 0 ||
		           (target.moveEffects & kFangUnnamedEffect) != 0) {
			return fail("battle: trainer AI flag 2 with Super Fang at a target badly poisoned, cursed or infatuated "
			            "is not measured");
		}
	}
	if (m.effect == Effect::AquaRing && own >= kRingHp) {
		c.chance(s, kRingOdds, 1);
	}
	if (m.effect == Effect::Endeavor) {
		if (theirs < kEndeavorTargetHp) {
			c.score[s] -= 1;
		} else {
			const std::uint32_t line = targetFirst(c, 1) ? kEndeavorSecondHp : kEndeavorFirstHp;
			c.score[s] += own > line ? -1 : 1;
		}
	}
	// The recoil moves: +1 with an ability that keeps the user from the recoil, unless the move hurts the target half
	// or less (battle-moves.md, Flare Blitz and Head Smash).
	if (std::ranges::contains(kRecoilEffects, static_cast<Effect>(m.effect)) &&
	    boostedScore(c.self, m, target, c.data) > kHalfScore &&
	    (self.ability == raw(Ability::RockHead) || self.ability == raw(Ability::MagicGuard))) {
		c.score[s] += 1;
	}
	if (m.effect == Effect::SuckerPunch && boostedScore(c.self, m, target, c.data) > kHalfScore) {
		c.chance(s, kSuckerFavourOdds, 1);
	} else if (m.effect == Effect::SuckerPunch) {
		c.score[s] -= 1;
	}
	if (m.effect == Effect::LowerSpeedChance && boostedScore(c.self, m, target, c.data) > kHalfScore &&
	    std::ranges::contains(kSlowingMoves, self.moves[s])) {
		if (targetFirst(c, 1)) {
			c.chance(s, kSlowingOdds, kSlowingFavour);
		} else {
			c.score[s] += kSlowingChange;
		}
	}
	if (m.effect == Effect::Selfdestruct) {
		if (auto r = scoreBlast(c, s, own); !r) {
			return r;
		}
	}
	if (m.effect == Effect::Feint) {
		if (auto r = scoreFeint(c, s); !r) {
			return r;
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
	return {};
}

}  // namespace pt::sim::battle
