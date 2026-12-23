#include <algorithm>
#include <format>
#include <optional>

#include "formats/save.h"

// The extra save block 1 (docs/re/saves.md, Extra block 1) and the sections with a CRC of their own (Section CRCs).
namespace pt::formats {
namespace {

using rom::le16, rom::le32;

constexpr std::size_t kSizeAt = 8, kIdAt = 12, kCrcAt = 14;
constexpr std::uint16_t kHallBlockId = 1;
// What section 10 (block 0 + 0x20C4) keeps for this block: the current copy's key, the one's before it, and the half the
// current one is in (+ 0x75C, + 0x770 and + 0x784).
constexpr std::size_t kCurrentKeyAt = 0x2820, kPreviousKeyAt = 0x2834, kCurrentHalfAt = 0x2848;

// The sections of block 0 that end in a CRC: 27, 28, 30, 31, 33, 34 and 35.
struct CheckedSection {
	std::size_t at, bytes;
};
constexpr std::array<CheckedSection, 7> kCheckedSections{{
	{0x8180, 0xBD0}, {0x8D50, 0xEA8}, {0xA4C0, 0x1000}, {0xB4C0, 0x1330}, {0xCE80, 0x30}, {0xCEB0, 0x10}, {0xCEC0, 0x48}}};
constexpr std::size_t kSectionCrcBytes = 4;  // the CRC, then two bytes it does not cover

}  // namespace

Result<std::uint16_t> readHallSpecies(Bytes chip, Bytes block0) {
	if (chip.size() < hallAt[1] + hallBytes + hallFooterSize)
		return std::unexpected(Error{std::format("save: {:#x} bytes hold no second extra block 1", chip.size())});
	if (block0.size() <= kCurrentHalfAt)
		return std::unexpected(Error{"save: block 0 ends before the extra block 1's keys"});
	// A copy's key, when its footer and CRC hold.
	const auto keyOf = [&](std::size_t half) -> std::optional<std::uint32_t> {
		const Bytes copy = chip.subspan(hallAt[half], hallBytes + hallFooterSize);
		if (le32(copy, hallBytes) != saveFooterMagic || le32(copy, hallBytes + kSizeAt) != hallBytes ||
			le16(copy, hallBytes + kIdAt) != kHallBlockId ||
			saveCrc16(copy.first(hallBytes + kCrcAt)) != le16(copy, hallBytes + kCrcAt))
			return std::nullopt;
		return le32(copy, 0);
	};
	const std::uint32_t currentKey = le32(block0, kCurrentKeyAt), previousKey = le32(block0, kPreviousKeyAt);
	const std::size_t current = block0[kCurrentHalfAt] == 0 ? 0 : 1, other = 1 - current;
	const auto a = keyOf(current), b = keyOf(other);
	std::size_t half = current;
	if (a != currentKey) {
		// The copy before it stands in only while both copies hold; alone, the other half's must be the current one.
		if (b != (a ? previousKey : currentKey))
			return std::uint16_t{0};
		half = other;
	}
	const Bytes data = chip.subspan(hallAt[half], hallBytes);
	std::uint16_t count = 0;
	for (std::size_t cell = 0; cell < hallSpeciesCount; ++cell) {
		bool any = false;
		for (const std::size_t column : hallColumnsAt)
			any = any || le16(data, column + 2 * cell) != 0;
		count = static_cast<std::uint16_t>(count + (any ? 1 : 0));
	}
	return count;
}

void renewSectionCrcs(std::span<std::uint8_t> state, Bytes loaded) {
	for (const auto &[at, bytes] : kCheckedSections) {
		const std::size_t covered = bytes - kSectionCrcBytes;
		const Bytes now = state.subspan(at, covered);
		if (!std::ranges::equal(now, loaded.subspan(at, covered))) {
			const std::uint16_t crc = saveCrc16(now);
			state[at + covered] = static_cast<std::uint8_t>(crc);
			state[at + covered + 1] = static_cast<std::uint8_t>(crc >> 8);
		}
	}
}

}  // namespace pt::formats
