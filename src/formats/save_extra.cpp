#include <format>
#include <optional>

#include "formats/save.h"

// The extra save block 1 (docs/re/saves.md, Extra block 1).
namespace pt::formats {
namespace {

using rom::le16, rom::le32;

constexpr std::size_t kCounterAt = 4, kSizeAt = 8, kIdAt = 12, kCrcAt = 14;
constexpr std::uint16_t kHallBlockId = 1;
// The keys section 10 keeps for the two copies, + 0x75C and + 0x770, in block 0 (section 10 starts at + 0x20C4).
constexpr std::array<std::size_t, 2> kHallKeysAt{0x2820, 0x2834};

}  // namespace

Result<std::uint16_t> readHallSpecies(Bytes chip, Bytes block0) {
	if (chip.size() < hallAt[1] + hallBytes + hallFooterSize)
		return std::unexpected(Error{std::format("save: {:#x} bytes hold no second extra block 1", chip.size())});
	if (block0.size() < kHallKeysAt[1] + 4)
		return std::unexpected(Error{"save: block 0 ends before the extra block 1's keys"});
	// A copy's footer counter, when its footer and CRC hold and its key is the one section 10 keeps for it.
	const auto valid = [&](std::size_t i) -> std::optional<std::uint32_t> {
		const Bytes copy = chip.subspan(hallAt[i], hallBytes + hallFooterSize);
		if (le32(copy, hallBytes) != saveFooterMagic || le32(copy, hallBytes + kSizeAt) != hallBytes ||
			le16(copy, hallBytes + kIdAt) != kHallBlockId ||
			saveCrc16(copy.first(hallBytes + kCrcAt)) != le16(copy, hallBytes + kCrcAt) ||
			le32(copy, 0) != le32(block0, kHallKeysAt[i]))
			return std::nullopt;
		return le32(copy, hallBytes + kCounterAt);
	};
	const auto a = valid(0), b = valid(1);
	if (!a && !b)
		return std::uint16_t{0};
	// Both: the higher counter, counted round, a tie keeping the first (as the Hall of Fame's; saves.md).
	const std::size_t at = b && (!a || static_cast<std::int32_t>(*b - *a) > 0) ? hallAt[1] : hallAt[0];
	const Bytes data = chip.subspan(at, hallBytes);
	std::uint16_t count = 0;
	for (std::size_t cell = 0; cell < hallSpeciesCount; ++cell) {
		bool any = false;
		for (const std::size_t column : hallColumnsAt)
			any = any || le16(data, column + 2 * cell) != 0;
		count = static_cast<std::uint16_t>(count + (any ? 1 : 0));
	}
	return count;
}

}  // namespace pt::formats
