// Trainer AI: flag 2's blocks for the moves that mark a side or a target (battle-moves.md, Lucky Chant;
// battle-moves-2.md: Miracle Eye; Worry Seed).

#include "sim/battle/ai_internal.h"

#include <algorithm>
#include <array>

namespace pt::sim::battle {
namespace {

// Flag 2's Lucky Chant (battle-moves.md, Lucky Chant): below 70% of its HP -1; else +1 when the target has been seen using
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

}  // namespace

Result<void> scoreMarks(Scoring &c, std::size_t s, const Move &m) {
	if (m.effect == Effect::LuckyChant) {
		scoreLuckyChant(c, s);
	}
	if (m.effect == Effect::MiracleEye) {
		scoreMiracleEye(c, s);
	}
	if (m.effect == Effect::Foresight) {
		scoreForesight(c, s);
	}
	if (m.effect == Effect::WorrySeed) {
		return scoreWorrySeed(c, s);
	}
	return {};
}

}  // namespace pt::sim::battle
