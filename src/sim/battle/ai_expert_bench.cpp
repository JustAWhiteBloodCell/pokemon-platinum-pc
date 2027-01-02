// Trainer AI: flag 2's blocks that weigh who could come in, U-turn and Healing Wish (battle-moves.md; battle-moves-3.md).

#include "sim/battle/ai_internal.h"

#include <algorithm>
#include <array>
#include <format>

namespace pt::sim::battle {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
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
		auto d = aiEstimate(b, grounded(c.target, used, c.gravity), used, c.data, speed, c.targetSpeed, c.targetScreens, c.acting, false);
		if (!d) {
			return std::unexpected(d.error());
		}
		best = std::max(best, *d);
	}
	return best;
}

// Whether a member of self's that could come in has a best estimate above its own, with the boost by type that self would have for
// its moves (battle-moves-4.md, Healing Wish).
Result<bool> strongerBehind(const Scoring &c) {
	auto own = bestEstimate(c, c.self, c.selfSpeed);
	if (!own) {
		return std::unexpected(own.error());
	}
	for (const Battler &r : c.selfBench) {
		Battler member = r;
		member.types = c.self.types;
		auto theirs = bestEstimate(c, member, 0);
		if (!theirs) {
			return std::unexpected(theirs.error());
		}
		if (*theirs > *own) {
			return true;
		}
	}
	return false;
}

// Flag 2's Healing Wish (battle-moves-4.md, Healing Wish): at its own HP of 80% or more, before the target, a draw for -5; else
// above 50% one for -1; else one for +1, which goes on to one for +1 without a super-effective move of its own and to one for +1 with
// a member whose best estimate is above its own; then at 30% or less a draw for +1.
constexpr std::uint32_t kWishWhole = 80, kWishHalf = 50, kWishLow = 30;
constexpr std::uint8_t kWishRareOdds = 192, kWishHalfOdds = 50, kWishOdds = 128;
constexpr int kWishKept = -5;

}  // namespace

Result<void> scoreHealingWish(Scoring &c, std::size_t s) {
	const std::uint32_t own = hpPercent(c.self);
	if (own >= kWishWhole && !targetFirst(c, 0)) {
		c.chance(s, kWishRareOdds, kWishKept);
		return {};
	}
	if (own > kWishHalf) {
		c.chance(s, kWishHalfOdds, -1);
		return {};
	}
	if (c.chance(s, kWishRareOdds, 1)) {
		const bool strong = std::ranges::any_of(c.moves, [&](const Move *m) { return m != nullptr && aiDamaging(*m) && boostedScore(c, *m) >= kDoubleScore; });
		if (!strong) {
			c.chance(s, kWishRareOdds, 1);
		}
		auto stronger = strongerBehind(c);
		if (!stronger) {
			return std::unexpected(stronger.error());
		}
		if (*stronger) {
			c.chance(s, kWishOdds, 1);
		}
	}
	if (own <= kWishLow) {
		c.chance(s, kWishOdds, 1);
	}
	return {};
}

namespace {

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

}  // namespace

// Flag 2's U-turn (battle-moves.md, U-turn): -1 at a target it hurts half or less; with a member to come in, -2 by
// chance under a super-effective threat, and -2 by chance when no member is stronger; else +1s by the target's HP and
// the order.
Result<void> scoreUTurn(Scoring &c, std::size_t s, const Move &m) {
	if (c.targetPartner != nullptr) {
		return fail("battle: trainer AI flag 2's U-turn in a double battle is not measured");
	}
	if (boostedScore(c, m) <= kHalfScore) {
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
	auto stronger = strongerBehind(c);
	if (!stronger) {
		return std::unexpected(stronger.error());
	}
	if (!*stronger && c.chance(s, kUTurnStayOdds, kUTurnFall)) {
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

}  // namespace pt::sim::battle
