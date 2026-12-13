#pragma once

#include <array>
#include <cstdint>

#include "fs/tree.h"
#include "rom/bytes.h"
#include "rom/rom.h"

// The berries' growth data and the berry patches' records (docs/design/berries.md).
namespace pt::formats::berries {

using rom::Bytes;
using rom::Error;
using rom::Result;

inline constexpr const char *kArchive = "itemtool/itemdata/nuts_data.narc";
inline constexpr std::size_t kBerries = 64;  // member = berry index - 1; item = index + kItemBase
inline constexpr std::uint16_t kItemBase = 148;
inline constexpr std::size_t kMemberSize = 12;

// What growth reads of a berry: the hours each stage lasts (+4), the moisture it loses each hour (+5) and the yield
// factor (+3).
struct Growth {
	std::uint8_t hours = 0, drying = 0, yield = 0;
	bool operator==(const Growth &) const = default;
};
using GrowthTable = std::array<Growth, kBerries>;

// Refuses a member of another size and hours of 0.
[[nodiscard]] Result<Growth> readGrowth(Bytes member);
// The kBerries members of kArchive. Refuses an archive of another count, and a member readGrowth refuses.
[[nodiscard]] Result<GrowthTable> readGrowthTable(const fs::Tree &tree);

// Save section 10's patch records (block 0 + kPatchesAt, kPatches of kPatchBytes).
inline constexpr std::size_t kPatchesAt = 0x20C4, kPatches = 128, kPatchBytes = 14;
inline constexpr std::uint8_t kLastStage = 5, kMostMoisture = 100, kMostPoints = 5, kLastMulch = 4;

struct Patch {
	std::uint8_t berry = 0;  // 0 none, 1-kBerries
	std::uint8_t stage = 0;  // 0 none, 1 planted ... kLastStage berries
	std::uint16_t minutesLeft = 0;  // in this stage
	std::uint16_t leftoverMinutes = 0;  // past the last whole hour of drying, 0-59
	std::uint8_t regrows = 0;
	std::uint16_t berries = 0;  // ready to pick, set as stage kLastStage begins
	std::uint8_t moisture = 0;  // 0-kMostMoisture
	std::uint8_t points = 0;  // yield points, 0-kMostPoints
	std::uint8_t mulch = 0;  // 0 none, 1-kLastMulch
	bool active = false;  // grown by the clock
	bool operator==(const Patch &) const = default;
};
using Patches = std::array<Patch, kPatches>;

inline constexpr std::size_t kPatchRecordBytes = kPatches * kPatchBytes;
using PatchRecords = std::array<std::uint8_t, kPatchRecordBytes>;

// The patches a new game starts with (tools/harness/berry_garden.py): overlay 57's table of kStartingPatches pairs of
// u16, a berry's item and a count, patch n from pair n. Each patch is ripe: the stage kLastStage, kStartingStages
// stage lengths left, the count ready, moisture full, kStartingPoints yield points, not active and no mulch. The game
// fills the patches past kStartingPatches from memory past the table, which no person names; these stay empty.
inline constexpr rom::CodeTable kStartingGarden{57, 0x220};
inline constexpr std::size_t kStartingPatches = 118, kStartingPairBytes = 4;
inline constexpr std::uint8_t kStartingPoints = 3;
inline constexpr std::uint16_t kStartingStages = 4;

// Refused: a table of another size, an item that is no berry.
[[nodiscard]] Result<Patches> startingGarden(Bytes table, const GrowthTable &growth);

// One record as stored. Refuses a record of another size and a field past its range; the byte at +7 is not read.
[[nodiscard]] Result<Patch> readPatch(Bytes record);
// The record's kPatchBytes, its unread bytes 0.
[[nodiscard]] std::array<std::uint8_t, kPatchBytes> patchBytes(const Patch &p);

}  // namespace pt::formats::berries
