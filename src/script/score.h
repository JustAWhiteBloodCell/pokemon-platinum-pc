#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "rom/bytes.h"
#include "rom/rom.h"
#include "script/state.h"

// The trainer score that command 608 adds to, from the ARM9 code (script-commands/600-699.md, Command 608).
namespace pt::script {

// A u16 of points for each event 608 names.
inline constexpr rom::CodeTable kScorePoints{std::nullopt, 0xE5C68};
inline constexpr std::size_t kScoreEvents = 51;

// The points of every event, in order. Refused: a table outside the code.
[[nodiscard]] Result<std::vector<std::uint16_t>> scorePoints(rom::Bytes arm9);

// The game records' caps (script-commands/400-499.md, Command 485): a byte for each record, 1 for the larger cap.
inline constexpr rom::CodeTable kRecordCapFlags{std::nullopt, 0x100984};

// Each record's cap, in id order. Refused: a table outside the code, a flag past 1.
[[nodiscard]] Result<std::vector<std::uint32_t>> recordCaps(rom::Bytes arm9);

// The coin prize counter's table (script-commands/600-699.md, Command 678): an item and a price, two halfwords, for
// each of its entries.
inline constexpr rom::CodeTable kPrizeTable{std::nullopt, 0xEC018};
inline constexpr std::size_t kPrizeEntries = 19, kPrizeHalfwords = 2;

// The table's halfwords, in order. Refused: a table outside the code.
[[nodiscard]] Result<std::vector<std::uint16_t>> prizes(rom::Bytes arm9);

// The move tutor's table (script-commands/700-799.md, Commands 742, 748 and 749): overlay 5's rows of a move, its
// four costs, two unused bytes and its group.
struct TutorMove {
	std::uint16_t move = 0;
	std::array<std::uint8_t, 4> costs{};
	std::uint8_t group = 0;
	bool operator==(const TutorMove &) const = default;
};
inline constexpr rom::CodeTable kTutorTable{5, 0x2FF64};  // 0x02200CE4 in RAM
inline constexpr std::size_t kTutorRows = 38, kTutorRowBytes = 12;
inline constexpr std::uint8_t kTutorGroups = 3;

// The rows, in order. Refused: a short table, a group past 2.
[[nodiscard]] Result<std::vector<TutorMove>> tutorMoves(rom::Bytes table);

// Which tutor rows each species can learn (script-commands/700-799.md, Commands 741 and 743-747): overlay 5's row for
// each species from 1, then rows for some forms (tutorRowOf); bit i of byte g allows the tutor's row 8g + i.
using TutorBits = std::array<std::uint8_t, 5>;
inline constexpr rom::CodeTable kTutorSpeciesTable{5, 0x3012C};  // 0x02200EAC in RAM
inline constexpr std::size_t kTutorSpeciesRows = 505;
// The rows, in order. Refused: a short table.
[[nodiscard]] Result<std::vector<TutorBits>> tutorSpecies(rom::Bytes table);
// The row of tutorSpecies for a species and form: species - 1, or past the species for the forms of Deoxys,
// Wormadam, Giratina, Shaymin and Rotom that have one; none for species 0 or past the table.
[[nodiscard]] std::optional<std::size_t> tutorRowOf(std::uint16_t species, std::uint8_t form);

// The Footstep House's table (script-commands/500-599.md, Command 570): overlay 5's row for each species from 0, a
// u16 kind of footprint (0 to kFootprintKinds - 1) and a u16 that is 1 when the species leaves a footprint.
struct Footprint {
	std::uint16_t kind = 0;
	bool leaves = false;
	bool operator==(const Footprint &) const = default;
};
inline constexpr rom::CodeTable kFootprintTable{5, 0x2ECD4};  // 0x021FFA54 in RAM
inline constexpr std::size_t kFootprintRows = 494, kFootprintRowBytes = 4;
inline constexpr std::uint16_t kFootprintKinds = 6;

// The rows, in species order. Refused: a short table, a kind past kFootprintKinds - 1, a second u16 past 1.
[[nodiscard]] Result<std::vector<Footprint>> footprints(rom::Bytes table);

// Amity Square's finds (script-commands/500-599.md, Command 535): kAccessoryGroups rows of kAccessoryBuckets
// accessory ids, u16 each.
inline constexpr rom::CodeTable kAccessoryFinds{std::nullopt, 0xEBF84};
inline constexpr std::size_t kAccessoryGroups = 6, kAccessoryBuckets = 10;

// The table's ids, row by row. Refused: a table outside the code.
[[nodiscard]] Result<std::vector<std::uint16_t>> accessoryFinds(rom::Bytes arm9);

// The ribbon table (script-commands/500-599.md, Commands 560, 561 and 563): each row's u32 at + 0 is a ribbon's party
// field.
inline constexpr rom::CodeTable kRibbonTable{std::nullopt, 0xF51AC};
inline constexpr std::size_t kRibbonCount = 80, kRibbonRowBytes = 12;

// Each ribbon's field, in order. Refused: a table outside the code, a field past 0xFFFF.
[[nodiscard]] Result<std::vector<std::uint16_t>> ribbonFields(rom::Bytes arm9);
// Each ribbon's name, its entry in message bank 535: the row's u16 at + 8 (script-commands/500-599.md, Commands 562
// and 581). Refused: a table outside the code.
inline constexpr std::size_t kRibbonNameAt = 8;
[[nodiscard]] Result<std::vector<std::uint16_t>> ribbonNames(rom::Bytes arm9);

// 804's table (script-commands/800-899.md, Command 804): rows of two u32s, the wins and the battle points.
inline constexpr rom::CodeTable kHallRewardTable{std::nullopt, 0xEC078};
inline constexpr std::size_t kHallRewardRows = 47, kHallRewardRowBytes = 8;
[[nodiscard]] Result<std::vector<HallReward>> hallRewards(rom::Bytes table);

// The rematch table (script-commands/100-199.md, Command 155): rows of six u16, a trainer and its five rematch teams,
// 0xFFFF for none at that level and 0 to end the row.
inline constexpr rom::CodeTable kRematchTable{5, 0x280C8};
inline constexpr std::size_t kRematchRows = 240, kRematchWords = 6;
using RematchRow = std::array<std::uint16_t, kRematchWords>;

// The rows, in order. Refused: a short table.
[[nodiscard]] Result<std::vector<RematchRow>> rematchRows(rom::Bytes table);

// Amity Square's table (script-commands/700-799.md, Command 737): a u16 for each of its entries.
inline constexpr rom::CodeTable kStrollTable{std::nullopt, 0xEBF64};
inline constexpr std::size_t kStrollEntries = 12;

// The table's entries, in order. Refused: a table outside the code.
[[nodiscard]] Result<std::vector<std::uint16_t>> strollTable(rom::Bytes arm9);

// 371's table (script-commands/300-399.md, Command 371): 24 bytes, read as bits.
inline constexpr rom::CodeTable kMapBlockTable{std::nullopt, 0xF04CC};
inline constexpr std::size_t kMapBlockTableBytes = 24;

// The word 371 writes: bit i set where byte i is not 0 (Input::mapBlockBits). Refused: a table outside the code.
[[nodiscard]] Result<std::uint32_t> mapBlockBits(rom::Bytes arm9);

}  // namespace pt::script
