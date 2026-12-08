#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "fs/tree.h"
#include "rom/rom.h"

// The save of a new game, as the game holds it when the introduction ends and play begins (docs/re/new-game.md).
namespace pt::sim::new_game {

// The game's clock as its RTC gives it.
struct Clock {
	std::uint8_t year = 26;  // years since 2000, 0-99
	std::uint8_t month = 1, day = 1;
	std::uint8_t weekday = 4;  // 0-6
	std::uint8_t hour = 12, minute = 0, second = 0;
	bool operator==(const Clock &) const = default;
};

// The console's user settings that a new game copies.
struct Firmware {
	std::uint64_t rtcOffset = 0;
	std::array<std::uint8_t, 6> mac{};
	std::uint8_t birthMonth = 1, birthDay = 1;
};

// Every input of a new game's save. Nothing here is read from the host: the frame counters, the key and the clocks are
// the game's at each moment (new-game.md, Inputs), so a run that pins them gets the same bytes.
struct NewGame {
	std::array<std::uint16_t, 8> name{};       // character codes as the save holds them, the end code after the last
	std::array<std::uint16_t, 8> rivalName{};  // as name
	std::uint8_t gender = 0;                   // 0 the boy, 1 the girl
	Firmware firmware{};
	Clock start{};                      // when NEW GAME starts its game
	std::uint32_t startFrames = 0;      // the frame counter at that reseed
	std::uint32_t section12Frames = 0;  // the frame counter a moment later, when section 12 is filled
	std::uint16_t section20Key = 0;     // from the console's vblank counter; any value encrypts the empty record
	Clock afterIntro{};                 // when the introduction ends
	std::uint32_t afterIntroFrames = 0;  // the frame counter at that reseed
	std::array<std::uint8_t, 12> onlineId{};  // the Wi-Fi login id: hardware entropy on the console
};

inline constexpr std::size_t kBerryPatchCount = 128;

// What a new game's save takes from the ROM (new-game.md names each table).
struct RomTables {
	std::array<std::uint8_t, 8> lookRecords{};  // by id & 7: column 0 of the look table, a record for the boy
	std::array<std::uint8_t, 16> looks{};       // each look record's first word; the girl's are 8 on
	std::array<std::uint8_t, 12> markers{};                     // section 5's twelve bytes
	std::array<std::uint8_t, 20> start{};                       // the start location record
	std::array<std::array<std::uint16_t, 2>, kBerryPatchCount> berryPairs{};  // (item, value)
	std::vector<std::uint8_t> berryHours;                        // per berry 1-64, hours a growth stage
	std::array<std::array<std::uint16_t, 4>, 4> section23{};    // section 23's four records
	std::uint16_t section10Word = 0;                             // section 10's bank word (new-game.md, Block 0)
	std::array<std::vector<std::uint16_t>, 18> boxNames;        // character codes
};

[[nodiscard]] rom::Result<RomTables> readRomTables(const fs::Tree &tree);

inline constexpr std::size_t kBlock0DataSize = 0xCF18, kBlock1DataSize = 0x121D0;

// The two blocks' data, without footers.
struct Blocks {
	std::vector<std::uint8_t> block0, block1;
};

// The seed both generators get at a reseed (rng.md, G3).
[[nodiscard]] std::uint32_t reseed(const Clock &clock, std::uint32_t frames);
// Days since 2000-01-01 as the game counts them; none for a clock it refuses.
[[nodiscard]] std::optional<std::uint32_t> dayCount(const Clock &clock);

// Refused: a gender other than 0 or 1, and a clock the game refuses.
[[nodiscard]] rom::Result<Blocks> newGameBlocks(const RomTables &tables, const NewGame &game);
// A save chip holding `blocks` as a first save: the upper half, both footers counting 1, every other byte 0xFF.
[[nodiscard]] std::vector<std::uint8_t> firstSaveChip(const Blocks &blocks);

// The player a front end names: character codes (at most 7) and gender.
struct Player {
	std::vector<std::uint16_t> name;
	bool girl = false;
};

// A save file to start a new game from: newGameBlocks at `clock` with frame counters 0, the player as the intro would
// name them, an empty rival's name and firmware of zeros, saved with the player on the start location's tile. Refused: a name longer than 7, and what newGameBlocks refuses.
[[nodiscard]] rom::Result<std::vector<std::uint8_t>> newGameFile(const RomTables &tables, const Clock &clock,
                                                                 const Player &player);

}  // namespace pt::sim::new_game
