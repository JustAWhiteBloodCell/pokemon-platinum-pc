#include "script/shop.h"

#include <bit>
#include <format>
#include <string>
#include <utility>

#include "formats/item.h"

namespace pt::script {

namespace {

std::unexpected<Error> fail(std::string what) { return std::unexpected(Error{std::move(what)}); }

}  // namespace

Result<std::vector<std::uint16_t>> shopItems(rom::Bytes arm9, std::uint32_t ramAddress, const Shop &shop,
											 std::uint8_t badges) {
	if (shop.byBadges) {
		std::vector<std::uint16_t> out;
		constexpr std::size_t kPairBytes = 4, kLevelAt = 2;  // an item, then the badges it needs
		const std::size_t table = kBadgeMart.offset;
		if (!rom::fits(arm9, table, kPairBytes * kBadgeMartPairs)) {
			return fail("327's badge mart table lies outside the ARM9 code");
		}
		const std::uint16_t most = kBadgeMartLevels[static_cast<std::size_t>(std::popcount(badges))];
		for (std::size_t i = 0; i < kBadgeMartPairs; ++i) {
			if (rom::le16(arm9, table + kPairBytes * i + kLevelAt) <= most) {
				out.push_back(rom::le16(arm9, table + kPairBytes * i));
			}
		}
		return out;
	}
	auto list = formats::item::readMartList(arm9, ramAddress, shop.list);
	if (!list) {
		return fail(std::format("328: {}", list.error().message));
	}
	return std::move(*list);
}

}  // namespace pt::script
