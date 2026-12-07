#include "script/shop.h"

#include <bit>
#include <format>
#include <optional>
#include <string>
#include <utility>

namespace pt::script {

namespace {

std::unexpected<Error> fail(std::string what) { return std::unexpected(Error{std::move(what)}); }

// The offset in `arm9` of `count` bytes at `address`, or none outside it.
std::optional<std::size_t> at(rom::Bytes arm9, std::uint32_t ramAddress, std::uint32_t address, std::size_t count) {
	if (address < ramAddress || !rom::fits(arm9, address - ramAddress, count)) {
		return std::nullopt;
	}
	return address - ramAddress;
}

}  // namespace

Result<std::vector<std::uint16_t>> shopItems(rom::Bytes arm9, std::uint32_t ramAddress, const Shop &shop,
											 std::uint8_t badges) {
	std::vector<std::uint16_t> out;
	if (shop.byBadges) {
		const auto table = at(arm9, ramAddress, badgeMartAddress, 4 * badgeMartPairs);
		if (!table) {
			return fail("327's badge mart table lies outside the ARM9 code");
		}
		const std::uint16_t most = badgeMartLevels[static_cast<std::size_t>(std::popcount(badges))];
		for (std::size_t i = 0; i < badgeMartPairs; ++i) {
			if (rom::le16(arm9, *table + 4 * i + 2) <= most) {
				out.push_back(rom::le16(arm9, *table + 4 * i));
			}
		}
		return out;
	}
	if (shop.list >= martLists) {
		return fail(std::format("328 asks for mart list {}, past the last, {}", shop.list, martLists - 1));
	}
	const auto lists = at(arm9, ramAddress, martListsAddress, 4 * martLists);
	if (!lists) {
		return fail("328's mart lists lie outside the ARM9 code");
	}
	const std::uint32_t address = rom::le32(arm9, *lists + 4 * shop.list);
	if (address > 0xFFFFFFFFu - 2 * (mostMartItems + 1)) {
		return fail(std::format("mart list {} runs outside the ARM9 code", shop.list));
	}
	for (std::size_t i = 0; i <= mostMartItems; ++i) {
		const auto item = at(arm9, ramAddress, address + static_cast<std::uint32_t>(2 * i), 2);
		if (!item) {
			return fail(std::format("mart list {} runs outside the ARM9 code", shop.list));
		}
		const std::uint16_t v = rom::le16(arm9, *item);
		if (v == 0xFFFF) {
			return out;
		}
		out.push_back(v);
	}
	return fail(std::format("mart list {} has more than {} items", shop.list, mostMartItems));
}

}  // namespace pt::script
