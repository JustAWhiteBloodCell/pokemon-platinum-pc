#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "rom/rom.h"

// Where the roaming Pokémon go (docs/re/encounters.md, Roaming Pokémon).
namespace pt::formats {

inline constexpr std::size_t kRoamerZones = 29, kRoamerNeighbours = 5;

// The zones by entry, and each entry's neighbours as entries: at least one, at most kRoamerNeighbours. No zone and no
// neighbour of an entry comes twice, so a draw that avoids one or two of them ends.
struct RoamerWays {
	std::array<std::uint16_t, kRoamerZones> zones{};
	std::array<std::vector<std::uint8_t>, kRoamerZones> neighbours{};
	bool operator==(const RoamerWays &) const = default;
};

// In the ARM9: a u32 zone for each entry; then for each a u16 count and room for kRoamerNeighbours u16 entries.
inline constexpr rom::CodeTable kRoamerZoneTable{{}, 0xEFB44}, kRoamerNeighbourTable{{}, 0xEFBB8};
inline constexpr std::size_t kRoamerZoneBytes = 4, kRoamerNeighbourBytes = 2 * (1 + kRoamerNeighbours);

// Refused: a short table, a zone past 16 bits, a count of 0 or past the room, a neighbour past the entries, and a zone
// or a neighbour of an entry that comes twice.
[[nodiscard]] rom::Result<RoamerWays> parseRoamerWays(rom::Bytes zones, rom::Bytes neighbours);
// The same from the player's ROM.
[[nodiscard]] rom::Result<RoamerWays> readRoamerWays(const rom::Image &image);

}  // namespace pt::formats
