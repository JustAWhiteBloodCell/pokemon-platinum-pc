#include "sim/bag.h"

#include <algorithm>
#include <format>

namespace pt::sim::bag {
namespace {

std::unexpected<rom::Error> fail(std::string message) { return std::unexpected(rom::Error{std::move(message)}); }

Result<std::size_t> pocketOf(std::span<const std::uint8_t> pockets, std::uint16_t item) {
	if (item == 0 || item >= pockets.size() || pockets[item] >= formats::pocketCount) {
		return fail(std::format("bag: item {} has no pocket", item));
	}
	return pockets[item];
}

}  // namespace

Result<std::uint16_t> count(const Bag &bag, std::span<const std::uint8_t> pockets, std::uint16_t item) {
	auto p = pocketOf(pockets, item);
	if (!p) {
		return std::unexpected(p.error());
	}
	auto held = std::ranges::find(bag[*p], item, &formats::ItemSlot::item);
	return held != bag[*p].end() ? held->count : std::uint16_t{0};
}

Result<bool> room(const Bag &bag, std::span<const std::uint8_t> pockets, std::uint16_t item, std::uint16_t n) {
	auto p = pocketOf(pockets, item);
	if (!p) {
		return std::unexpected(p.error());
	}
	const std::uint32_t most = *p == static_cast<std::size_t>(formats::Pocket::machines) ? machineLimit : limit;
	const auto &pocket = bag[*p];
	auto held = std::ranges::find(pocket, item, &formats::ItemSlot::item);
	if (held != pocket.end()) {
		return std::uint32_t{held->count} + n <= most;
	}
	return pocket.size() < formats::pocketSlots[*p];
}

Result<void> add(Bag &bag, std::span<const std::uint8_t> pockets, std::uint16_t item, std::uint16_t n) {
	auto fits = room(bag, pockets, item, n);
	if (!fits) {
		return std::unexpected(fits.error());
	}
	if (!*fits) {
		return fail(std::format("bag: no room for {} of item {}", n, item));
	}
	auto &pocket = bag[pockets[item]];
	auto held = std::ranges::find(pocket, item, &formats::ItemSlot::item);
	if (held != pocket.end()) {
		held->count = static_cast<std::uint16_t>(held->count + n);
	} else {
		pocket.push_back({item, n});
	}
	const auto kind = static_cast<formats::Pocket>(pockets[item]);
	if (kind == formats::Pocket::machines || kind == formats::Pocket::berries) {
		std::ranges::stable_sort(pocket, {}, &formats::ItemSlot::item);
	}
	return {};
}

Result<void> take(Bag &bag, std::span<const std::uint8_t> pockets, std::uint16_t item, std::uint16_t n) {
	auto p = pocketOf(pockets, item);
	if (!p) {
		return std::unexpected(p.error());
	}
	auto &pocket = bag[*p];
	auto held = std::ranges::find(pocket, item, &formats::ItemSlot::item);
	if (held == pocket.end()) {
		return fail(std::format("bag: no item {} to take", item));
	}
	if (held->count < n) {
		return fail(std::format("bag: {} of item {} held, {} asked", held->count, item, n));
	}
	held->count = static_cast<std::uint16_t>(held->count - n);
	if (held->count == 0) {
		pocket.erase(held);
	}
	return {};
}

}  // namespace pt::sim::bag
