// Route 222's size record: what the engine computes (docs/re/script-commands/400-499.md, Commands 449-452).

#include "script/sizes.h"

#include <cstddef>

namespace pt::script {

namespace {

// A row of overlay 5's size table (RAM 0x021FF508): a key at or past `low` gives `base` + (key − low) / `step`.
struct SizeRow {
	std::uint16_t base, step, low;
};
constexpr std::array<SizeRow, 16> kSizeRows{{{290, 1, 0},
											 {300, 1, 10},
											 {400, 2, 110},
											 {500, 4, 310},
											 {600, 20, 710},
											 {700, 50, 2710},
											 {800, 100, 7710},
											 {900, 150, 17710},
											 {1000, 150, 32710},
											 {1100, 100, 47710},
											 {1200, 50, 57710},
											 {1300, 20, 62710},
											 {1400, 5, 64710},
											 {1500, 2, 65210},
											 {1600, 1, 65410},
											 {1700, 1, 65510}}};
// The rows whose `low` the pick reads; a key past them all takes kLastSizeRow, whose `low` may be above it.
constexpr std::size_t kPickedRows = 14, kLastSizeRow = 15;
constexpr std::uint32_t kIvBits = 5, kIvLow = 0xF, kTenthsPerTenMillimetres = 1000, kMillimetresPerTenInches = 254;

std::uint32_t iv(std::uint32_t ivs, std::uint32_t n) { return ivs >> (kIvBits * n) & kIvLow; }

}  // namespace

std::uint16_t sizeKey(std::uint32_t personality, std::uint32_t ivs) {
	const std::uint32_t p = personality & 0xFFFF;
	const std::uint32_t high = ((iv(ivs, 1) ^ iv(ivs, 2)) * iv(ivs, 0)) ^ (p & 0xFF);
	const std::uint32_t low = ((iv(ivs, 5) ^ iv(ivs, 4)) * iv(ivs, 3)) ^ (p >> 8);
	return static_cast<std::uint16_t>(high * 256 + low);
}

std::int64_t sizeTenths(std::uint16_t key, std::uint32_t height) {
	std::size_t row = kLastSizeRow;
	for (std::size_t i = 1; i <= kPickedRows; ++i) {
		if (key < kSizeRows[i].low) {
			row = i - 1;
			break;
		}
	}
	const SizeRow &r = kSizeRows[row];
	// Signed and truncating, as the game divides: a key below the last row's `low` gives a negative step.
	const std::int64_t millimetres =
		static_cast<std::int64_t>(height) * (r.base + (static_cast<std::int64_t>(key) - r.low) / r.step) / 10;
	return (millimetres * kTenthsPerTenMillimetres / kMillimetresPerTenInches + 5) / 10;
}

}  // namespace pt::script
