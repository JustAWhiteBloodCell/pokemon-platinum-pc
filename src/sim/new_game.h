#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "fs/tree.h"
#include "rom/rom.h"

// A new game's battery save, as the game's "new game" step leaves its two blocks before the intro
// (docs/re/new-game.md): every section's fresh contents, money 3,000, flag 0x960 and the start location.
namespace pt::sim::new_game {

inline constexpr std::size_t sectionCount = 37;
// Block 0's sections: where each starts and its size (new-game.md, Sections).
extern const std::array<std::uint32_t, sectionCount> sectionOffset;
extern const std::array<std::uint32_t, sectionCount> sectionSize;

// What the fresh state takes from the ROM.
struct RomTables {
	std::array<std::uint8_t, 20> start{};        // the start location record (zone, warp, x, z, facing)
	std::array<std::uint8_t, 12> markers{};      // section 5's twelve bytes at +0xA9
	std::array<std::vector<std::uint16_t>, 18> boxNames;  // character codes
};

[[nodiscard]] rom::Result<RomTables> readRomTables(const fs::Tree &tree);

// The clock the game reads when the new game starts.
struct Clock {
	std::uint16_t year = 2026;  // 2000-2099
	std::uint8_t month = 1, day = 1, hour = 12, minute = 0, second = 0;
};

// Days from 2000-01-01 to the clock's date, and seconds from 2000-01-01 00:00:00 to the clock.
[[nodiscard]] std::uint32_t daysSince2000(const Clock &clock);
[[nodiscard]] std::uint64_t secondsSince2000(const Clock &clock);

// Block 0 without its footer (0xCF18 bytes) and block 1 without its footer, as the game holds them after the "new
// game" step on that clock. The bytes that depend on the random seed (new-game.md, Not built) are left zero.
struct Blocks {
	std::vector<std::uint8_t> block0, block1;
};
[[nodiscard]] Blocks freshBlocks(const RomTables &tables, const Clock &clock);

// The offsets of block 0 that freshBlocks leaves zero where the game writes values drawn from the seed.
[[nodiscard]] std::vector<std::pair<std::uint32_t, std::uint32_t>> seededRanges();

}  // namespace pt::sim::new_game
