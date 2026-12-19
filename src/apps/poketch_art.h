#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "formats/g2d.h"
#include "fs/tree.h"

// The Pokétch's pictures from the player's ROM (docs/re/poketch-art.md): the color changer's colour sets and the
// marking map's background and sprites, from graphic/poketch.narc.
namespace pt::apps {

inline constexpr std::string_view kPoketchArchive = "graphic/poketch.narc";
// Eight colour sets, each two rows of 16 colours: the app's palette and a second one.
inline constexpr std::size_t kColorSets = 8, kRowColors = 16, kSetColors = 2 * kRowColors;
// The marking map's background covers the whole lower screen.
inline constexpr unsigned kMapWidth = 256, kMapHeight = 192;

struct PoketchArt {
	std::array<std::array<std::uint16_t, kSetColors>, kColorSets> colorSets{};  // 15-bit colours
	formats::g2d::Tiles mapTiles;
	formats::g2d::Screen mapScreen;
	formats::g2d::Tiles markTiles;
	formats::g2d::Cells markCells;
};

// Reads and checks the members: 4-bit colours with all eight sets, a 256 x 192 map screen whose every tile is in its
// tiles, 4-bit tiles. An error names the member.
[[nodiscard]] rom::Result<PoketchArt> readPoketchArt(const fs::Tree &tree);

// The marking map's background at (x, y) of the lower screen: a colour index 0-15 in the colour set's first row.
[[nodiscard]] std::uint8_t mapIndex(const PoketchArt &art, unsigned x, unsigned y);

}  // namespace pt::apps
