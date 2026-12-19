#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "rom/rom.h"

// The marking map's places (docs/re/poketch-art.md, The marking map's places): where the Pokétch's marking map puts
// the player's square, the roaming Pokémon and its four fixed markers, from overlay 25's tables.
namespace pt::apps {

inline constexpr std::uint32_t kPlacesOverlay = 25;
inline constexpr std::size_t kBlockColumns = 30, kBlockRows = 33, kRoamerPlaces = 29, kFixedMarkers = 4;
// A map block is 32 x 32 tiles of the overworld's grid.
inline constexpr std::int32_t kBlockTiles = 32;
// Fixed marker n shows while this variable + n is not 0.
inline constexpr std::uint16_t kFixedMarkerVariable = 0x4036;

struct RoamerPlace {
	std::uint16_t zone = 0;
	std::array<std::uint8_t, 2> at{};  // on the DS's lower screen
};

struct MapPlaces {
	std::array<std::uint16_t, kBlockColumns> columns{};  // a map block's x on the lower screen, by its column
	std::array<std::uint16_t, kBlockRows> rows{};        // and its y, by its row
	std::array<RoamerPlace, kRoamerPlaces> roamers{};
	std::array<std::array<std::uint8_t, 2>, kFixedMarkers> markers{};
};

// Reads the tables; refused: an overlay 25 that is missing, compressed or too short, and a place off the screen.
[[nodiscard]] rom::Result<MapPlaces> readMapPlaces(const rom::Image &image);
// The same from overlay 25's file.
[[nodiscard]] rom::Result<MapPlaces> parseMapPlaces(rom::Bytes overlay);

}  // namespace pt::apps
