#include "sim/battle/balls.h"

#include <algorithm>
#include <array>
#include <format>

#include "sim/battle/constants.h"

namespace pt::sim::battle {
namespace {

constexpr std::uint32_t kPlain = 10;
constexpr std::uint8_t kCaveTerrain = 5, kWaterTerrain = 7;  // BattleState::terrain's numbers

using Rule = std::uint32_t (*)(const BattleState &, const ThrowAt &);

template <std::uint32_t Tenths>
std::uint32_t always(const BattleState &, const ThrowAt &) {
	return Tenths;
}

std::uint32_t net(const BattleState &state, const ThrowAt &at) {
	const auto &types = state.battlers[at.foe & 3].types;
	const bool caught = std::ranges::any_of(types, [](std::uint8_t t) { return t == raw(Type::Water) || t == raw(Type::Bug); });
	return caught ? 30 : kPlain;
}

std::uint32_t dive(const BattleState &state, const ThrowAt &) {
	return state.terrain == kWaterTerrain ? 35 : kPlain;
}

std::uint32_t nest(const BattleState &state, const ThrowAt &at) {
	constexpr std::uint32_t kLevels = 40;
	const std::uint32_t level = state.battlers[at.foe & 3].level;
	return level < kLevels ? std::max(kLevels - level, kPlain) : kPlain;
}

std::uint32_t repeat(const BattleState &, const ThrowAt &at) {
	return at.caughtBefore ? 30 : kPlain;
}

std::uint32_t timer(const BattleState &state, const ThrowAt &) {
	constexpr std::uint32_t kMost = 40;
	return std::min<std::uint32_t>(kPlain + state.turns, kMost);
}

std::uint32_t dusk(const BattleState &state, const ThrowAt &at) {
	constexpr std::uint8_t kNightFrom = 20, kNightTo = 4;
	return at.hour >= kNightFrom || at.hour < kNightTo || state.terrain == kCaveTerrain ? 35 : kPlain;
}

std::uint32_t quick(const BattleState &state, const ThrowAt &) {
	return state.turns == 0 ? 40 : kPlain;
}

// By item number, from the Master Ball's 1; the Master Ball's factor is not used, as it always catches.
constexpr std::array<Rule, 16> kBalls{
	always<kPlain>,  // Master
	always<20>,      // Ultra
	always<15>,      // Great
	always<kPlain>,  // Poké
	always<15>,      // Safari
	net,
	dive,
	nest,
	repeat,
	timer,
	always<kPlain>,  // Luxury
	always<kPlain>,  // Premier
	dusk,
	always<kPlain>,  // Heal
	quick,
	always<kPlain>,  // Cherish
};

}  // namespace

rom::Result<std::uint32_t> ballTenths(const BattleState &state, std::uint16_t ball, const ThrowAt &at) {
	if (ball == 0 || ball > kBalls.size()) {
		return std::unexpected(rom::Error{std::format("battle: item {} is not a ball", ball)});
	}
	return kBalls[ball - 1](state, at);
}

}  // namespace pt::sim::battle
