#include "apps/dex_screen.h"

#include <algorithm>
#include <string>

#include "apps/menu_draw.h"
#include "formats/species.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

constexpr char kArchive[] = "resource/eng/zukan/zukan.narc";
constexpr std::uint16_t kDigit0 = 0x121;
constexpr std::int32_t kMarkLeft = 54, kKnobX = 248, kKnobTop = 58, kKnobTravel = 54;
constexpr std::size_t kPlateCell = 0, kMarkCell = 1, kKnobCell = 2;
constexpr std::uint8_t kCentrePalette = 1, kFarPalette = 7, kFarthest = 3;  // a row k from the centre: 7 + min(k, 3)
constexpr std::int32_t kPictureX = 56, kPictureY = 80;

template <class T>
Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(kArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(Error{std::string(kArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

Result<std::vector<formats::Message>> bank(const fs::Tree &tree, std::uint16_t n, std::size_t glyphs, std::size_t needed) {
	auto file = tree.member("msgdata/pl_msg.narc", n);
	auto out = file ? formats::readBank(*file, glyphs) : std::unexpected(Error{file.error().message});
	if (out && out->size() < needed) {
		return std::unexpected(Error{"bank " + std::to_string(n) + ": fewer than " + std::to_string(needed) + " messages"});
	}
	return out;
}

// Rows [from, from + rows) of a screen, with their top-left tile at (tx, ty).
void drawPart(render::Picture &out, const formats::g2d::Screen &screen, const formats::g2d::Tiles &tiles,
			  std::span<const std::uint16_t> colors, unsigned from, unsigned rows, unsigned tx, unsigned ty) {
	const unsigned columns = screen.width / 8, height = screen.height / 8;
	for (unsigned r = 0; r < rows && from + r < height; ++r) {
		for (unsigned c = 0; c < columns && tx + c < 32; ++c) {
			const formats::g2d::ScreenEntry &e = screen.at(c, from + r);
			if (e.tile >= tiles.count()) {
				continue;
			}
			for (unsigned y = 0; y < 8; ++y) {
				for (unsigned x = 0; x < 8; ++x) {
					const std::uint8_t v = tiles.pixel(e.tile, e.flipX ? 7 - x : x, e.flipY ? 7 - y : y);
					const std::size_t i = std::size_t{e.palette} * 16 + v;
					if (v != 0 && i < colors.size()) {
						putPixel15(out, (tx + c) * 8 + x, (ty + r) * 8 + y, colors[i]);
					}
				}
			}
		}
	}
}

// The sprites' colours with hardware row `row` first, for cells whose OAM names row 0. The file loads from row 1, and
// the game adds 1 to a cell's own row.
formats::g2d::Palettes fromRow(const formats::g2d::Palettes &p, std::uint8_t row) {
	formats::g2d::Palettes out = p;
	const std::size_t at = std::min(std::size_t{row > 0 ? row - 1u : 0u} * 16, p.colors.size());
	out.colors.assign(p.colors.begin() + static_cast<std::ptrdiff_t>(at), p.colors.end());
	return out;
}

// Letters of the outlined font, its values 1, 2 and 3 in the palette's colours 3, 2 and 1.
void writeOutlined(render::Picture &out, const formats::Font &font, std::span<const std::uint16_t> codes, std::int64_t x,
				   std::int64_t y, std::span<const std::uint16_t> colors) {
	for (const std::uint16_t code : codes) {
		if (code < 1 || code > font.glyphs.size()) {
			continue;
		}
		const std::size_t g = code - 1u;
		for (int gy = 0; gy < formats::Font::cell; ++gy) {
			for (int gx = 0; gx < formats::Font::cell; ++gx) {
				const std::uint8_t v = font.glyphs[g][static_cast<std::size_t>(gy * formats::Font::cell + gx)];
				if (v != 0 && 4u - v < colors.size()) {
					putPixel15(out, x + gx, y + gy, colors[4u - v]);
				}
			}
		}
		x += g < font.widths.size() ? font.widths[g] : formats::Font::cell;
	}
}

std::uint16_t color(std::span<const std::uint16_t> colors, std::size_t i) { return i < colors.size() ? colors[i] : 0; }

std::vector<std::uint16_t> digits(unsigned value, unsigned count) {
	std::vector<std::uint16_t> out(count);
	for (unsigned i = count; i-- > 0; value /= 10) {
		out[i] = static_cast<std::uint16_t>(kDigit0 + value % 10);
	}
	return out;
}

}  // namespace

Result<DexArt> readDexArt(const fs::Tree &tree) {
	auto colors = member<formats::g2d::Palettes>(tree, 0, formats::g2d::readPalettes);
	auto tiles = member<formats::g2d::Tiles>(tree, 28, formats::g2d::readTiles);
	auto back = member<formats::g2d::Screen>(tree, 38, formats::g2d::readScreen);
	auto inset = member<formats::g2d::Screen>(tree, 39, formats::g2d::readScreen);
	auto bars = member<formats::g2d::Screen>(tree, 40, formats::g2d::readScreen);
	auto spriteColors = member<formats::g2d::Palettes>(tree, 3, formats::g2d::readPalettes);
	auto cells = member<formats::g2d::Cells>(tree, 79, formats::g2d::readCells);
	auto spriteTiles = member<formats::g2d::Tiles>(tree, 81, formats::g2d::readTiles);
	auto unknownCells = member<formats::g2d::Cells>(tree, 109, formats::g2d::readCells);
	auto unknownTiles = member<formats::g2d::Tiles>(tree, 111, formats::g2d::readTiles);
	if (!unknownCells || !unknownTiles) {
		return std::unexpected(!unknownCells ? unknownCells.error() : unknownTiles.error());
	}
	if (unknownCells->cells.empty()) {
		return std::unexpected(Error{std::string(kArchive) + " member 109: no cells"});
	}
	if (!colors || !tiles || !back || !inset || !bars || !spriteColors || !cells || !spriteTiles) {
		return std::unexpected(!colors ? colors.error() : !tiles ? tiles.error() : !back ? back.error() : !inset ? inset.error()
							   : !bars ? bars.error() : !spriteColors ? spriteColors.error() : !cells ? cells.error()
																	  : spriteTiles.error());
	}
	if (cells->cells.size() <= kKnobCell || spriteColors->colors.size() < 16 * 12 || colors->colors.size() < 16) {
		return std::unexpected(Error{std::string(kArchive) + ": too few cells or colours for the list page"});
	}
	auto fontFile = tree.member("graphic/pl_font.narc", 0);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	auto rowFontFile = tree.member("graphic/pl_font.narc", 2);
	auto rowFont = rowFontFile ? formats::readFont(*rowFontFile) : std::unexpected(Error{rowFontFile.error().message});
	if (!font || !rowFont) {
		return std::unexpected(Error{"the Pokédex's fonts: " + (!font ? font.error() : rowFont.error()).message});
	}
	auto words = bank(tree, kDexWordsBank, font->glyphs.size(), std::size_t{kDexCaughtWord} + 1);
	auto names = bank(tree, kDexNamesBank, font->glyphs.size(), formats::dex::speciesCount + 1);
	auto regionalFile = tree.member("poketool/pl_pokezukan.narc", 0);
	auto regional = regionalFile ? formats::readRegionalDex(*regionalFile, formats::dex::speciesCount)
								 : std::unexpected(Error{regionalFile.error().message});
	if (!words || !names || !regional) {
		return std::unexpected(Error{"the Pokédex's words: " + (!words ? words.error() : !names ? names.error() : regional.error()).message});
	}
	auto data = tree.archive("application/zukanlist/zkn_data/zukan_data.narc");
	if (!data) {
		return std::unexpected(data.error());
	}
	std::vector<rom::Bytes> spans;
	for (std::size_t i = 0; i < data->size(); ++i) {
		auto part = data->member(i);
		if (!part) {
			return std::unexpected(part.error());
		}
		spans.push_back(*part);
	}
	auto lists = formats::dex::readLists(spans);
	if (!lists) {
		return std::unexpected(Error{"zukan_data.narc: " + lists.error().message});
	}
	return DexArt{std::move(colors->colors), std::move(*tiles), std::move(*back), std::move(*inset), std::move(*bars),
				  std::move(*spriteTiles), std::move(*spriteColors), std::move(*cells), std::move(*unknownTiles), std::move(*unknownCells), std::move(*font), std::move(*rowFont),
				  std::move(*words), std::move(*names), std::move(*regional), std::move(*lists)};
}

Result<DexScreen> openDexScreen(const DexArt &art, const sim::dex::Bits &seen, const sim::dex::Bits &caught,
								bool national) {
	auto listing = sim::dex::list(art.lists, seen, caught, national, {}, false);
	if (!listing) {
		return std::unexpected(listing.error());
	}
	return DexScreen{std::move(*listing), national};
}

std::uint16_t dexRowNumber(const DexArt &art, const DexScreen &screen, std::size_t row) {
	const auto &rows = screen.listing.rows;
	if (row >= rows.size() || !rows[row]) {
		return static_cast<std::uint16_t>(row + 1);
	}
	const std::uint16_t species = screen.listing.entries[*rows[row]].species;
	if (screen.national) {
		return species;
	}
	return species < art.regional.size() ? art.regional[species] : 0;
}

void stepDexScreen(DexScreen &screen, const input::Actions &pressed) {
	using input::Action;
	if (input::has(pressed, Action::Cancel)) {
		screen.closed = true;
		return;
	}
	const std::size_t count = screen.listing.rows.size();
	if (input::has(pressed, Action::Down) && screen.cursor + 1u < count) {
		++screen.cursor;
	} else if (input::has(pressed, Action::Up) && screen.cursor > 0) {
		--screen.cursor;
	}
}

render::Picture dexListPicture(const DexArt &art, const DexScreen &screen) {
	render::Picture out{{256, 192}, std::vector<std::uint8_t>(256 * 192 * 4)};
	const auto background = rgbaOf15(art.colors[0]);
	for (std::size_t i = 0; i < out.rgba.size(); i += 4) {
		std::copy(background.begin(), background.end(), out.rgba.begin() + static_cast<std::ptrdiff_t>(i));
	}
	drawPart(out, art.back, art.tiles, art.colors, 0, 24, 0, 0);
	drawPart(out, art.inset, art.tiles, art.colors, 0, art.inset.height / 8, 1, 4);

	// The rows, the farthest from the centre first, so that nearer ones lie over them.
	const auto &rows = screen.listing.rows;
	for (int distance = kDexCentre; distance >= 0; --distance) {
		for (const int r : {kDexCentre - distance, kDexCentre + distance}) {
			if (distance == 0 && r != kDexCentre) {
				continue;
			}
			const std::int64_t at = std::int64_t{screen.cursor} + r - kDexCentre;
			if (at < 0 || at >= static_cast<std::int64_t>(rows.size()) || (distance == 0 && r != kDexCentre)) {
				continue;
			}
			const auto row = static_cast<std::size_t>(at);
			const std::int32_t cx = kDexRowX[static_cast<std::size_t>(r) + 1], cy = kDexRowY[static_cast<std::size_t>(r) + 1];
			const auto palette = static_cast<std::uint8_t>(distance == 0 ? kCentrePalette : kFarPalette + std::min<int>(distance, kFarthest));
			const formats::g2d::Palettes colors = fromRow(art.spriteColors, palette);
			drawCellAt(out, art.cells, kPlateCell, art.spriteTiles, colors, cx, cy);
			// The row's words, a 120 x 16 bitmap from 64 left of the centre and 8 above it.
			writeOutlined(out, art.rowFont, digits(dexRowNumber(art, screen, row), 3), cx - 64 + 22, cy - 8, colors.colors);
			const std::uint16_t species = rows[row] ? screen.listing.entries[*rows[row]].species : 0;
			if (species < art.names.size()) {
				writeOutlined(out, art.rowFont, characters(art.names[species]), cx - 64 + 49, cy - 8, colors.colors);
			}
			if (rows[row] && screen.listing.entries[*rows[row]].caught) {
				drawCellAt(out, art.cells, kMarkCell, art.spriteTiles, colors, cx - kMarkLeft, cy);
			}
		}
	}
	if (screen.cursor < rows.size() && !rows[screen.cursor]) {
		drawCellAt(out, art.unknownCells, 0, art.unknownTiles, art.spriteColors, kPictureX, kPictureY);
	}
	const std::int32_t knobY = kKnobTop + (rows.size() > 1 ? static_cast<std::int32_t>(screen.cursor * kKnobTravel / rows.size()) : 0);
	drawCellAt(out, art.cells, kKnobCell, art.spriteTiles, fromRow(art.spriteColors, kCentrePalette), kKnobX, knobY);

	drawPart(out, art.bars, art.tiles, art.colors, 29, 3, 0, 0);
	drawPart(out, art.bars, art.tiles, art.colors, 0, 6, 0, 18);

	const std::uint16_t ink = color(art.colors, 2), shadow = color(art.colors, 1);
	writeLetters(out, art.font, characters(art.words[kDexSeenWord]), 8, 152, ink, shadow);
	writeLetters(out, art.font, characters(art.words[kDexCaughtWord]), 128, 152, ink, shadow);
	writeLetters(out, art.font, digits(static_cast<unsigned>(screen.listing.entries.size()), 3), 48, 170, ink, shadow);
	writeLetters(out, art.font, digits(static_cast<unsigned>(screen.listing.caught()), 3), 180, 170, ink, shadow);
	return out;
}

}  // namespace pt::apps
