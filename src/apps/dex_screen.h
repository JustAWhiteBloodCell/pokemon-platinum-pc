#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"
#include "sim/dex.h"

// The Pokédex's screen (docs/design/pokedex-screen.md): its list page on the upper screen.
namespace pt::apps {

// The list page shows nine rows on an arc; row 4 is the cursor's.
inline constexpr std::uint8_t kDexRowsShown = 9, kDexCentre = 4;
// Each row's centre, by its place on the arc (pokedex-screen.md, The list page): row r sits at entry r + 1.
inline constexpr std::array<std::int16_t, 11> kDexRowX{189, 185, 181, 177, 175, 170, 175, 177, 181, 185, 180};
inline constexpr std::array<std::int16_t, 11> kDexRowY{12, 22, 26, 42, 58, 82, 106, 122, 138, 142, 152};

// The art (pokedex-screen.md, The list page): resource/eng/zukan/zukan.narc member 0's colours, member 28's tiles,
// members 38, 39 and 40's screens; the sprites' tiles 81, colours 3 and cells 79; pl_font member 0; banks 697 (the
// page's words) and 412 (the species' names).
struct DexArt {
	std::vector<std::uint16_t> colors;
	formats::g2d::Tiles tiles;
	formats::g2d::Screen back, inset, bars;
	formats::g2d::Tiles spriteTiles;
	formats::g2d::Palettes spriteColors;
	formats::g2d::Cells cells;
	formats::g2d::Tiles unknownTiles;  // the picture box's mark for a number not seen
	formats::g2d::Cells unknownCells;
	formats::Font font, rowFont;  // pl_font.narc members 0 and 2
	std::vector<formats::Message> words, names;
	std::vector<std::uint16_t> regional;  // each species' regional number, pl_pokezukan.narc
	formats::dex::Lists lists;                 // the list orders, zukan_data.narc
};
inline constexpr std::uint16_t kDexWordsBank = 697, kDexNamesBank = 412;
inline constexpr std::uint16_t kDexSeenWord = 0, kDexCaughtWord = 1;
[[nodiscard]] rom::Result<DexArt> readDexArt(const fs::Tree &tree);

// The list page while it is open: the list and the cursor's row in it.
struct DexScreen {
	sim::dex::Listing listing;
	bool national = false;
	std::uint16_t cursor = 0;
	bool closed = false;
};

// The number a row shows: in the national list the species, else its regional number; a gap shows its place in the
// whole order, its row + 1.
// The list page as it opens, its cursor on the first row.
[[nodiscard]] rom::Result<DexScreen> openDexScreen(const DexArt &art, const sim::dex::Bits &seen,
                                                  const sim::dex::Bits &caught, bool national);
[[nodiscard]] std::uint16_t dexRowNumber(const DexArt &art, const DexScreen &screen, std::size_t row);

// One frame: Up and Down move the cursor a row within the list; Cancel closes the page.
void stepDexScreen(DexScreen &screen, const input::Actions &pressed);

// The list page, 256 x 192, opaque, without the Pokémon's picture: layer 3 (screen 38, and 39 at tile (1, 4)); the
// rows' sprites and the scroll knob; layer 2 (screen 40: its rows 29-31 at the top, rows 0-5 from row 18); the counts'
// words on layer 1.
[[nodiscard]] render::Picture dexListPicture(const DexArt &art, const DexScreen &screen);

}  // namespace pt::apps
