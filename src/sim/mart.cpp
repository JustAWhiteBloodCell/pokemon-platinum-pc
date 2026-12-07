#include "sim/mart.h"

#include <algorithm>
#include <format>

namespace pt::sim::mart {

namespace {

using rom::Error;

Result<std::uint32_t> priceOf(std::span<const std::uint16_t> prices, std::uint16_t item) {
	if (item >= prices.size()) {
		return std::unexpected(Error{std::format("mart: item {} has no price", item)});
	}
	if (prices[item] == 0) {
		return std::unexpected(Error{std::format("mart: item {} is not sold or bought", item)});
	}
	return prices[item];
}

}  // namespace

Result<bool> buy(bag::Bag &bag, std::uint32_t &money, std::span<const std::uint16_t> prices,
				 std::span<const std::uint8_t> pockets, std::uint16_t item, std::uint16_t n) {
	auto price = priceOf(prices, item);
	if (!price) {
		return std::unexpected(price.error());
	}
	const std::uint32_t total = *price * n;
	if (n == 0 || total > money) {
		return std::unexpected(Error{std::format("mart: {} of item {} cost {}, the money is {}", n, item, total, money)});
	}
	bag::Bag next = bag;
	if (auto added = bag::add(next, pockets, item, n); !added) {
		return std::unexpected(added.error());
	}
	bool bonus = false;
	if (item == pokeBall && n >= premierFrom) {
		bonus = bag::add(next, pockets, premierBall, 1).has_value();
	}
	bag = std::move(next);
	money -= total;
	return bonus;
}

Result<std::uint32_t> sell(bag::Bag &bag, std::uint32_t &money, std::span<const std::uint16_t> prices,
						   std::span<const std::uint8_t> pockets, std::uint16_t item, std::uint16_t n) {
	auto price = priceOf(prices, item);
	if (!price) {
		return std::unexpected(price.error());
	}
	bag::Bag next = bag;
	if (auto taken = bag::take(next, pockets, item, n); !taken || n == 0) {
		return std::unexpected(taken ? Error{"mart: nothing to sell"} : taken.error());
	}
	const std::uint32_t paid = *price / 2 * n;
	bag = std::move(next);
	money = std::min(moneyLimit, money + paid);
	return paid;
}

}  // namespace pt::sim::mart
