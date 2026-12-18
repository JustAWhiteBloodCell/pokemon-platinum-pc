// Trainer AI: flag 2's blocks for the moves that mark a side or a target (battle-moves.md, Lucky Chant;
// battle-moves-2.md, Miracle Eye).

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

}  // namespace

void scoreMarks(Scoring &c, std::size_t s, const Move &m) {
	if (m.effect == Effect::LuckyChant) {
		scoreLuckyChant(c, s);
	}
	if (m.effect == Effect::MiracleEye) {
		scoreMiracleEye(c, s);
	}
}

}  // namespace pt::sim::battle
