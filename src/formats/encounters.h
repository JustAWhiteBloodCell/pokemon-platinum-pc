#pragma once

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

#include "rom/rom.h"

// Wild encounter records and the zone header table that names them (docs/re/encounter-tables.md).
namespace pt::formats {

using rom::Bytes;
using rom::Error;
using rom::Result;

struct GrassSlot {
	std::uint8_t level = 0;
	std::uint16_t species = 0;
};

struct WaterSlot {
	std::uint8_t maxLevel = 0, minLevel = 0;
	std::uint16_t species = 0;
};

struct WaterTable {
	std::uint32_t rate = 0;  // 0: no slots
	std::array<WaterSlot, 5> slots{};
};

struct EncounterRecord {
	std::uint32_t grassRate = 0;  // 0: no grass, and every grass field below is zero
	std::array<GrassSlot, 12> grass{};
	std::array<std::uint16_t, 2> swarm{}, day{}, night{};
	std::array<std::uint16_t, 4> radar{};
	std::array<std::uint32_t, 2> unknown8C{};  // 0 or 100 each
	std::uint32_t formIndex = 0;  // 0-8 (encounter-tables.md)
	std::array<std::uint16_t, 10> dualSlot{};  // two per other cartridge
	WaterTable surf, unusedF8, oldRod, goodRod, superRod;
};

// A member of pl_enc_data.narc. Species must be 1 to `speciesCount`.
Result<EncounterRecord> readEncounterRecord(Bytes data, std::size_t speciesCount);

struct Zone {
	static constexpr std::uint16_t noEncounters = 0xFFFF;
	std::uint8_t area = 0, unknown1 = 0;
	std::uint16_t matrix = 0, script = 0, levelScript = 0, messages = 0;
	std::array<std::uint16_t, 2> music{};  // day and night (encounter-tables.md)
	std::uint16_t encounters = noEncounters, events = 0;
	std::array<std::uint8_t, 6> rest{};
};

// How many members each archive a zone names has; a zone naming past one is refused.
struct ZoneLimits {
	std::size_t areas = 0, matrices = 0, scripts = 0, messageBanks = 0, encounterRecords = 0, eventFiles = 0;
};

// The 22 zones a daily swarm can be in, u32 each, in overlay 6 (encounter-tables.md, Swarms; script-commands/
// 200-299.md, Command 227).
inline constexpr rom::CodeTable kSwarmTable{6, 0xAF50};
inline constexpr std::size_t kSwarmZones = 22;
// The table's zones, each below `zoneCount`, from its bytes.
Result<std::array<std::uint16_t, kSwarmZones>> parseSwarmZones(Bytes table);
// The same from the player's ROM.
Result<std::array<std::uint16_t, kSwarmZones>> readSwarmZones(const rom::Image &image);

// The Pokémon Mansion garden's 16 species, u32 each, in arc/encdata_ex.narc member 8 (script-commands/400-499.md,
// Commands 492 and 493), each 1 to `speciesCount`.
inline constexpr std::string_view kGardenArchive = "arc/encdata_ex.narc";
inline constexpr std::size_t kGardenMember = 8, kGardenSpecies = 16;
Result<std::array<std::uint16_t, kGardenSpecies>> parseGardenSpecies(Bytes table, std::size_t speciesCount);

// Each zone header's + 0x15 byte, which the save keeps for the zone the player is in (saves.md, Block 0, 0x12EA).
inline constexpr std::size_t kZoneHeaderSize = 24, kZoneByteAt = 0x15;
Result<std::vector<std::uint8_t>> readZoneBytes(const rom::Image &image);

// The zone headers, 24 bytes each (encounter-tables.md).
inline constexpr rom::CodeTable kZoneTable{std::nullopt, 0xE601C};
inline constexpr std::size_t zoneCount = 593;

// The zone table from the ARM9 code.
Result<std::vector<Zone>> readZones(Bytes arm9, const ZoneLimits &limits);

}  // namespace pt::formats
