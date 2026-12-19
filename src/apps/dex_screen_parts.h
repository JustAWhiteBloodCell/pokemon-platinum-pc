#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "apps/dex_screen.h"
#include "apps/menu_draw.h"

// What the Pokédex's pages share (dex_screen.cpp, dex_screen_entry.cpp, dex_screen_area.cpp): the archives, the
// pictures' pieces and the font's outlined letters.
namespace pt::apps::dex_parts {

using rom::Error;
using rom::Result;

inline constexpr char kArchive[] = "resource/eng/zukan/zukan.narc";

inline constexpr char kFootprints[] = "poketool/pokefoot/pokefoot.narc";

inline constexpr std::uint16_t kDigit0 = 0x121;  // the font's code for 0
// zukan.narc's members (pokedex-screen.md).
enum ZukanMember : std::size_t {
	kListColors = 0, kListSpriteColors = 3, kEntryColors = 6, kTitleColors = 12, kTypeColors = 13, kAreaColors = 14,
	kNationalColors = 24, kListTiles = 28, kRouteSheet = 30, kOtherSheet = 31, kEntryTiles = 33, kListBack = 38,
	kListInset = 39, kListBars = 40, kNationalBars = 42, kEntryBack = 50, kEntryTop = 51, kEntryRing = 52, kEntryBox = 54,
	kEntryBars = 57, kAreaMap = 64, kListCells = 79, kListSpriteTiles = 81, kTypeCells = 88, kTypeTiles = 90,
	kBannerCells = 91, kBannerTiles = 93, kMarkerCells = 106, kMarkerTiles = 108, kUnknownCells = 109, kUnknownTiles = 111,
};

// pokefoot.narc's members: the colours, the cells, then species s's tiles at s + kFootTilesBefore.
inline constexpr std::size_t kFootColors = 0, kFootCells = 2, kFootTilesBefore = 3;

inline constexpr std::uint16_t kRowFont = 2, kRegionalMember = 0;  // pl_font.narc's for the rows; pl_pokezukan.narc's
inline constexpr std::uint32_t kScreenColumns = kScreenWidth / kTileSize, kScreenRows = kScreenHeight / kTileSize;

inline constexpr unsigned kNumberDigits = 3, kDecimal = 10;

// The palette's colours for the words: the letters and their shadow.
inline constexpr std::size_t kInkColor = 2, kShadowColor = 1;

// The outlined font's values 1, 2 and 3 take colours 3, 2 and 1: colour kOutlineFlip - value.
inline constexpr unsigned kOutlineFlip = 4;

// A row's words: a 120 x 16 bitmap from kRowWordsLeft left of the row's centre and kRowWordsUp above it, its number
// and name from these x in it.
inline constexpr std::int32_t kRowWordsLeft = 64, kRowWordsUp = 8, kRowNumberX = 22, kRowNameX = 49;

inline constexpr std::size_t kWordsNeeded = 125;  // bank 697 to the forms page's last word, message 124
inline constexpr std::int32_t kMarkLeft = 54, kKnobX = 248, kKnobTop = 58, kKnobTravel = 54;

inline constexpr std::size_t kPlateCell = 0, kMarkCell = 1, kKnobCell = 2;

// A row k from the centre takes palette 7 + min(k, 3).
inline constexpr std::uint8_t kCentrePalette = 1, kFarPalette = 7, kFarthest = 3;
inline constexpr std::int32_t kPictureX = 56, kPictureY = 80;

inline constexpr std::size_t kUnknownCell = 0, kListSpriteRows = 12;

// The list page's bars: the top's rows from kTopBarRow to the screen's top, the bottom's first rows at kBottomBarAt.
inline constexpr unsigned kTopBarRow = 29, kTopBarRows = 3, kBottomBarRows = 6, kBottomBarAt = 18;

inline constexpr std::array<unsigned, 2> kInsetAt{1, 4};  // in tiles
// The counts' words and numbers.
inline constexpr std::array<std::int64_t, 2> kSeenAt{8, 152}, kCaughtAt{128, 152}, kSeenCountAt{48, 170}, kCaughtCountAt{180, 170};

template <class T>
inline Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(kArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(Error{std::string(kArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

template <class T>
inline Result<T> footMember(const fs::Tree &tree, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(kFootprints, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(Error{std::string(kFootprints) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

inline Result<std::vector<formats::Message>> bank(const fs::Tree &tree, std::uint16_t n, std::size_t glyphs, std::size_t needed) {
	auto file = tree.member(kBankArchive, n);
	auto out = file ? formats::readBank(*file, glyphs) : std::unexpected(Error{file.error().message});
	if (out && out->size() < needed) {
		return std::unexpected(Error{"bank " + std::to_string(n) + ": fewer than " + std::to_string(needed) + " messages"});
	}
	return out;
}

// Rows [from, from + rows) of a screen, with their top-left tile at (tx, ty).
inline void drawPart(render::Picture &out, const formats::g2d::Screen &screen, const formats::g2d::Tiles &tiles,
			  std::span<const std::uint16_t> colors, unsigned from, unsigned rows, unsigned tx, unsigned ty) {
	const unsigned columns = screen.width / kTileSize, height = screen.height / kTileSize;
	for (unsigned r = 0; r < rows && from + r < height; ++r) {
		for (unsigned c = 0; c < columns && tx + c < kScreenColumns; ++c) {
			const formats::g2d::ScreenEntry &e = screen.at(c, from + r);
			if (e.tile >= tiles.count()) {
				continue;
			}
			for (unsigned y = 0; y < kTileSize; ++y) {
				for (unsigned x = 0; x < kTileSize; ++x) {
					const std::uint8_t v = tiles.pixel(e.tile, e.flipX ? kTileSize - 1 - x : x, e.flipY ? kTileSize - 1 - y : y);
					const std::size_t i = std::size_t{e.palette} * kRowColors + v;
					if (v != 0 && i < colors.size()) {
						putPixel15(out, (tx + c) * kTileSize + x, (ty + r) * kTileSize + y, colors[i]);
					}
				}
			}
		}
	}
}

// The sprites' colours with hardware row `row` first, for cells whose OAM names row 0. The file loads from row 1, and
// the game adds 1 to a cell's own row.
inline formats::g2d::Palettes fromRow(const formats::g2d::Palettes &p, std::uint8_t row) {
	formats::g2d::Palettes out = p;
	const std::size_t at = std::min(std::size_t{row > 0 ? row - 1u : 0u} * kRowColors, p.colors.size());
	out.colors.assign(p.colors.begin() + static_cast<std::ptrdiff_t>(at), p.colors.end());
	return out;
}

// Letters of the outlined font, its values 1, 2 and 3 in the palette's colours 3, 2 and 1.
inline void writeOutlined(render::Picture &out, const formats::Font &font, std::span<const std::uint16_t> codes, std::int64_t x,
				   std::int64_t y, std::span<const std::uint16_t> colors) {
	for (const std::uint16_t code : codes) {
		if (code < 1 || code > font.glyphs.size()) {
			continue;
		}
		const std::size_t g = code - 1u;
		for (int gy = 0; gy < formats::Font::cell; ++gy) {
			for (int gx = 0; gx < formats::Font::cell; ++gx) {
				const std::uint8_t v = font.glyphs[g][static_cast<std::size_t>(gy * formats::Font::cell + gx)];
				if (v != 0 && kOutlineFlip - v < colors.size()) {
					putPixel15(out, x + gx, y + gy, colors[kOutlineFlip - v]);
				}
			}
		}
		x += g < font.widths.size() ? font.widths[g] : formats::Font::cell;
	}
}

// The sprites' colours from hardware row `row` on, for cells whose OAM rows count from there.
inline formats::g2d::Palettes from(const formats::g2d::Palettes &p, std::size_t row) {
	formats::g2d::Palettes out = p;
	out.colors.erase(out.colors.begin(), out.colors.begin() + static_cast<std::ptrdiff_t>(std::min(row * kRowColors, p.colors.size())));
	return out;
}

inline std::uint16_t color(std::span<const std::uint16_t> colors, std::size_t i) { return i < colors.size() ? colors[i] : 0; }

inline std::vector<std::uint16_t> digits(unsigned value, unsigned count) {
	std::vector<std::uint16_t> out(count);
	for (unsigned i = count; i-- > 0; value /= kDecimal) {
		out[i] = static_cast<std::uint16_t>(kDigit0 + value % kDecimal);
	}
	return out;
}

// A screen-sized picture in one colour.
inline render::Picture filled(std::uint16_t color) {
	render::Picture out{{kScreenWidth, kScreenHeight}, std::vector<std::uint8_t>(std::size_t{kScreenWidth} * kScreenHeight * render::kRgbaBytes)};
	const auto rgba = rgbaOf15(color);
	for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes) {
		std::copy(rgba.begin(), rgba.end(), out.rgba.begin() + static_cast<std::ptrdiff_t>(i));
	}
	return out;
}

// A screen-sized picture, clear.
inline render::Picture clearScreen() {
	return {{kScreenWidth, kScreenHeight}, std::vector<std::uint8_t>(std::size_t{kScreenWidth} * kScreenHeight * render::kRgbaBytes)};
}

// The entry page's places (pokedex-screen.md, The entry page).
inline constexpr std::int32_t kPlateX = 172, kPlateY = 32, kCategoryX = 114, kCategoryY = 44, kCategoryWidth = 136;

inline constexpr std::int32_t kTitleX = 16, kFrameX = 192, kFrameY = 52, kFootX = 120, kFootY = 88;

inline constexpr std::array<std::int32_t, 2> kTypeX{170, 220};

inline constexpr std::int32_t kTypeY = 72, kLabelX = 152, kValueX = 184, kHeightY = 88, kWeightY = 104, kEntryY = 136;

inline constexpr std::uint16_t kTitleWord = 102, kHeightWord = 9, kWeightWord = 10;

inline constexpr std::size_t kFrameCell = 17, kFootCell = 0;

// The entry page's colours: the list's rows and its upper rows used here, the title's row and the types' rows.
inline constexpr std::size_t kListRows = 12, kListUpperRow = 7, kListUpperRows = 5, kTypeColorRows = 5;

// The layers' places in tiles: the top, the ring and the box.
inline constexpr std::array<unsigned, 2> kTopAt{0, 3}, kRingAt{12, 8}, kBoxAt{0, 16};

// The entry's lines are centred on the screen, or from kEntryLeft when the widest is kEntryWidest or wider.
inline constexpr std::int64_t kEntryWidest = 240, kEntryLeft = 8, kLineHeight = 16;

// The sprites' hardware rows: the type icons' cells count from row 2, the footprint's from 7.
inline constexpr std::size_t kTitleRow = 1, kTypeRows = 2, kFootRow = 7;

// The type icon's cell for each type; type 9 has none.
inline constexpr std::array<std::int8_t, 18> kTypeCell{0, 6, 14, 10, 8, 5, 11, 7, 9, -1, 1, 3, 2, 4, 15, 13, 16, 12};

// The size page's words on layer 1 (pokedex-screen.md, The size page), its height and weight checks alike: the
// heading (bank 697), centred; in the left box the species' name, the label and `value`, in the right box the player's
// name, the label and the player's own word; and the page's title.
struct SizeWords {
	std::uint16_t heading, label, player, species;
};
void drawSizeWords(render::Picture &out, const DexArt &art, const DexEntryArt &page, const SizeWords &words,
				   const formats::Message &value, std::span<const std::uint16_t> player);

}  // namespace pt::apps::dex_parts
