#pragma once

#include <cstdint>
#include <span>

#include "rom/rom.h"
#include "sim/bag.h"

// Buying and selling at a mart (docs/design/shop-screen.md, The deal): what money and the bag become.
namespace pt::sim::mart {

using rom::Result;

inline constexpr std::uint32_t moneyLimit = 999'999;
inline constexpr std::uint16_t pokeBall = 4, premierBall = 12, premierFrom = 10;

// `prices` gives each item's price, `pockets` its bag pocket. An item neither names is refused.

// Buys `n` of `item` at its price each: refused when the money is short, the price is 0 or the bag has no room. Ten
// Poké Balls or more bring one Premier Ball too, when it fits. Returns whether it came. On an error nothing changes.
[[nodiscard]] Result<bool> buy(bag::Bag &bag, std::uint32_t &money, std::span<const std::uint16_t> prices,
							   std::span<const std::uint8_t> pockets, std::uint16_t item, std::uint16_t n);

// Sells `n` of `item` at half its price each, rounded down: refused for a price of 0 or fewer held. Money stops at
// moneyLimit. Returns the money received. On an error nothing changes.
[[nodiscard]] Result<std::uint32_t> sell(bag::Bag &bag, std::uint32_t &money, std::span<const std::uint16_t> prices,
										 std::span<const std::uint8_t> pockets, std::uint16_t item, std::uint16_t n);

}  // namespace pt::sim::mart
