#include "sim/bag.h"

#include <algorithm>
#include <format>

namespace pt::sim::bag {
namespace {

std::unexpected<rom::Error> fail(std::string message) { return std::unexpected(rom::Error{std::move(message)}); }

template <typename B>
auto first(B &bag, std::uint16_t item) -> decltype(&bag[0][0]) {
	for (auto &pocket : bag) {
		auto it = std::ranges::find(pocket, item, &formats::ItemSlot::item);
		if (it != pocket.end()) {
			return &*it;
		}
	}
	return nullptr;
}

Result<std::size_t> pocketOf(std::span<const std::uint8_t> pockets, std::uint16_t item) {
	if (item == 0 || item >= pockets.size() || pockets[item] >= formats::pocketCount) {
		return fail(std::format("bag: item {} has no pocket", item));
	}
	return pockets[item];
}

}  // namespace

std::uint16_t count(const Bag &bag, std::uint16_t item) {
	const formats::ItemSlot *slot = first(bag, item);
	return slot ? slot->count : 0;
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
	return pocket.size() < formats::pocketSlots[*p] && n <= most;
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
	return {};
}

Result<void> take(Bag &bag, std::uint16_t item, std::uint16_t n) {
	for (auto &pocket : bag) {
		auto held = std::ranges::find(pocket, item, &formats::ItemSlot::item);
		if (held == pocket.end()) {
			continue;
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
	return fail(std::format("bag: no item {} to take", item));
}

}  // namespace pt::sim::bag
