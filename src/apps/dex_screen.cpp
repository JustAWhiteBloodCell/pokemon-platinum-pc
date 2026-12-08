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
constexpr char kFootprints[] = "poketool/pokefoot/pokefoot.narc";
constexpr std::uint16_t kDigit0 = 0x121;
constexpr std::size_t kWordsNeeded = 104;  // bank 697 to the area page's title, message 103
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

template <class T>
Result<T> footMember(const fs::Tree &tree, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(kFootprints, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(Error{std::string(kFootprints) + " member " + std::to_string(n) + ": " + out.error().message});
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

// The sprites' colours from hardware row `row` on, for cells whose OAM rows count from there.
formats::g2d::Palettes from(const formats::g2d::Palettes &p, std::size_t row) {
	formats::g2d::Palettes out = p;
	out.colors.erase(out.colors.begin(), out.colors.begin() + static_cast<std::ptrdiff_t>(std::min(row * 16, p.colors.size())));
	return out;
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
	auto nationalBars = member<formats::g2d::Screen>(tree, 42, formats::g2d::readScreen);
	if (!nationalBars) {
		return std::unexpected(nationalBars.error());
	}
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
	auto words = bank(tree, kDexWordsBank, font->glyphs.size(), kWordsNeeded);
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
				  std::move(*nationalBars),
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
	if (screen.entry) {
		if (input::has(pressed, Action::Cancel)) {
			screen.entry = screen.area = false;
		} else if (screen.area) {
			screen.area = !input::has(pressed, Action::Left);
			++screen.areaFrames;
		} else {
			screen.area = input::has(pressed, Action::Right);
			screen.areaFrames = 0;
		}
		return;
	}
	if (input::has(pressed, Action::Cancel)) {
		screen.closed = true;
		return;
	}
	const std::size_t count = screen.listing.rows.size();
	if (input::has(pressed, Action::Confirm)) {
		screen.entry = screen.cursor < count && screen.listing.rows[screen.cursor].has_value();
		return;
	}
	if (input::has(pressed, Action::Down) && screen.cursor + 1u < count) {
		++screen.cursor;
	} else if (input::has(pressed, Action::Up) && screen.cursor > 0) {
		--screen.cursor;
	}
}

namespace {

// The 3D layer's sheet: its opaque pixels over the picture.
void putSheet(render::Picture &out, const formats::Image &sheet, std::int32_t x0, std::int32_t y0) {
	for (std::uint32_t y = 0; y < sheet.height; ++y) {
		for (std::uint32_t x = 0; x < sheet.width; ++x) {
			const std::size_t from = (std::size_t{y} * sheet.width + x) * 4;
			const std::int64_t tx = std::int64_t{x0} + x, ty = std::int64_t{y0} + y;
			if (from + 3 >= sheet.rgba.size() || sheet.rgba[from + 3] == 0 || tx < 0 || ty < 0 || tx >= 256 || ty >= 192) {
				continue;
			}
			const std::size_t to = (static_cast<std::size_t>(ty) * 256 + static_cast<std::size_t>(tx)) * 4;
			std::copy_n(sheet.rgba.begin() + static_cast<std::ptrdiff_t>(from), 4, out.rgba.begin() + static_cast<std::ptrdiff_t>(to));
		}
	}
}

}  // namespace

render::Picture dexListPicture(const DexArt &art, const DexScreen &screen, const formats::Image *picture) {
	render::Picture out{{256, 192}, std::vector<std::uint8_t>(256 * 192 * 4)};
	const auto background = rgbaOf15(art.colors[0]);
	for (std::size_t i = 0; i < out.rgba.size(); i += 4) {
		std::copy(background.begin(), background.end(), out.rgba.begin() + static_cast<std::ptrdiff_t>(i));
	}
	drawPart(out, art.back, art.tiles, art.colors, 0, 24, 0, 0);
	drawPart(out, art.inset, art.tiles, art.colors, 0, art.inset.height / 8, 1, 4);
	if (picture != nullptr) {
		putSheet(out, *picture, kDexPictureX, kDexPictureY);
	}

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

	const formats::g2d::Screen &bars = screen.national ? art.nationalBars : art.bars;
	drawPart(out, bars, art.tiles, art.colors, 29, 3, 0, 0);
	drawPart(out, bars, art.tiles, art.colors, 0, 6, 0, 18);

	const std::uint16_t ink = color(art.colors, 2), shadow = color(art.colors, 1);
	writeLetters(out, art.font, characters(art.words[kDexSeenWord]), 8, 152, ink, shadow);
	writeLetters(out, art.font, characters(art.words[kDexCaughtWord]), 128, 152, ink, shadow);
	writeLetters(out, art.font, digits(static_cast<unsigned>(screen.listing.entries.size()), 3), 48, 170, ink, shadow);
	writeLetters(out, art.font, digits(static_cast<unsigned>(screen.listing.caught()), 3), 180, 170, ink, shadow);
	return out;
}

namespace {

// The entry page's places (pokedex-screen.md, The entry page).
constexpr std::int32_t kPlateX = 172, kPlateY = 32, kCategoryX = 114, kCategoryY = 44, kCategoryWidth = 136;
constexpr std::int32_t kTitleX = 16, kFrameX = 192, kFrameY = 52, kFootX = 120, kFootY = 88;
constexpr std::array<std::int32_t, 2> kTypeX{170, 220};
constexpr std::int32_t kTypeY = 72, kLabelX = 152, kValueX = 184, kHeightY = 88, kWeightY = 104, kEntryY = 136;
constexpr std::uint16_t kTitleWord = 102, kHeightWord = 9, kWeightWord = 10;
constexpr std::size_t kFrameCell = 17;
// The sprites' hardware rows: the type icons' cells count from row 2, the footprint's from 7.
constexpr std::size_t kTitleRow = 1, kTypeRows = 2, kFootRow = 7;
// The type icon's cell for each type; type 9 has none.
constexpr std::array<std::int8_t, 18> kTypeCell{0, 6, 14, 10, 8, 5, 11, 7, 9, -1, 1, 3, 2, 4, 15, 13, 16, 12};

std::vector<std::vector<std::uint16_t>> lines(const formats::Message &m) {
	std::vector<std::vector<std::uint16_t>> out(1);
	for (const formats::Token &t : m.tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.back().push_back(t.code);
		} else if (t.kind == formats::Token::Kind::Layout && t.code == formats::text::newline) {
			out.emplace_back();
		}
	}
	return out;
}

}  // namespace

Result<DexEntryArt> readDexEntryArt(const fs::Tree &tree) {
	auto colors = member<formats::g2d::Palettes>(tree, 6, formats::g2d::readPalettes);
	auto tiles = member<formats::g2d::Tiles>(tree, 33, formats::g2d::readTiles);
	auto back = member<formats::g2d::Screen>(tree, 50, formats::g2d::readScreen);
	auto top = member<formats::g2d::Screen>(tree, 51, formats::g2d::readScreen);
	auto ring = member<formats::g2d::Screen>(tree, 52, formats::g2d::readScreen);
	auto box = member<formats::g2d::Screen>(tree, 54, formats::g2d::readScreen);
	auto bars = member<formats::g2d::Screen>(tree, 57, formats::g2d::readScreen);
	auto national = member<formats::g2d::Palettes>(tree, 24, formats::g2d::readPalettes);
	if (!national || national->colors.size() < 16) {
		return std::unexpected(national ? Error{std::string(kArchive) + " member 24: no colours"} : national.error());
	}
	auto list = member<formats::g2d::Palettes>(tree, 3, formats::g2d::readPalettes);
	auto title = member<formats::g2d::Palettes>(tree, 12, formats::g2d::readPalettes);
	auto types = member<formats::g2d::Palettes>(tree, 13, formats::g2d::readPalettes);
	auto foot = footMember<formats::g2d::Palettes>(tree, 0, formats::g2d::readPalettes);
	auto typeTiles = member<formats::g2d::Tiles>(tree, 90, formats::g2d::readTiles);
	auto typeCells = member<formats::g2d::Cells>(tree, 88, formats::g2d::readCells);
	auto footCells = footMember<formats::g2d::Cells>(tree, 2, formats::g2d::readCells);
	for (const Error *e : {colors ? nullptr : &colors.error(), tiles ? nullptr : &tiles.error(), back ? nullptr : &back.error(),
						   top ? nullptr : &top.error(), ring ? nullptr : &ring.error(), box ? nullptr : &box.error(),
						   bars ? nullptr : &bars.error(), list ? nullptr : &list.error(), title ? nullptr : &title.error(),
						   types ? nullptr : &types.error(), foot ? nullptr : &foot.error(),
						   typeTiles ? nullptr : &typeTiles.error(), typeCells ? nullptr : &typeCells.error(),
						   footCells ? nullptr : &footCells.error()}) {
		if (e != nullptr) {
			return std::unexpected(*e);
		}
	}
	if (list->colors.size() < 12 * 16 || title->colors.size() < 16 || types->colors.size() < 5 * 16 ||
		foot->colors.size() < 16 || colors->colors.size() < 16 || typeCells->cells.size() <= kFrameCell ||
		footCells->cells.empty()) {
		return std::unexpected(Error{std::string(kArchive) + ": too few colours or cells for the entry page"});
	}
	// Hardware rows 0-12 as the page loads them: colours 3's row 0, 12, 13's five rows, the footprints', 3's rows 7-11.
	formats::g2d::Palettes sprites = *list;
	const auto rows = [](const std::vector<std::uint16_t> &c, std::size_t first, std::size_t count) {
		return std::span(c).subspan(first * 16, count * 16);
	};
	sprites.colors.clear();
	for (const auto part : {rows(list->colors, 0, 1), rows(title->colors, 0, 1), rows(types->colors, 0, 5),
							rows(foot->colors, 0, 1), rows(list->colors, 7, 5)}) {
		sprites.colors.insert(sprites.colors.end(), part.begin(), part.end());
	}
	return DexEntryArt{std::move(colors->colors), std::move(*tiles), std::move(*back), std::move(*top), std::move(*ring),
					   std::move(*box), std::move(*bars),
					   std::vector<std::uint16_t>(national->colors.begin(), national->colors.begin() + 16), std::move(sprites), std::move(*typeTiles), std::move(*typeCells),
					   std::move(*footCells)};
}

Result<DexEntry> readDexEntry(const fs::Tree &tree, const DexArt &art, std::uint16_t species, std::uint16_t number,
							  bool caught, bool national, std::array<std::uint8_t, 2> types,
							  const sim::dex::EntryText &banks) {
	if (species < 1 || species > formats::dex::speciesCount) {
		return std::unexpected(Error{"the entry page: no species " + std::to_string(species)});
	}
	for (const std::uint8_t t : types) {
		if (t >= kTypeCell.size() || kTypeCell[t] < 0) {
			return std::unexpected(Error{"the entry page: no icon for type " + std::to_string(t)});
		}
	}
	const std::size_t glyphs = art.font.glyphs.size(), count = formats::dex::speciesCount + 1;
	auto entry = bank(tree, banks.entry, glyphs, count);
	auto category = bank(tree, banks.category, glyphs, count);
	auto height = bank(tree, banks.height, glyphs, count);
	auto weight = bank(tree, banks.weight, glyphs, count);
	auto footprint = footMember<formats::g2d::Tiles>(tree, std::size_t{species} + 3, formats::g2d::readTiles);
	if (!entry || !category || !height || !weight || !footprint) {
		return std::unexpected(!entry ? entry.error() : !category ? category.error() : !height ? height.error()
							   : !weight ? weight.error() : footprint.error());
	}
	const std::uint16_t measured = caught ? species : 0;
	return DexEntry{species, number, caught, national, types, (*entry)[species], (*category)[measured], (*height)[measured],
					(*weight)[measured], std::move(*footprint)};
}

render::Picture dexEntryPicture(const DexArt &art, const DexEntryArt &page, const DexEntry &entry,
								const formats::Image *picture) {
	std::vector<std::uint16_t> colors = page.colors;
	if (entry.national) {
		std::ranges::copy(page.nationalRow, colors.begin());
	}
	render::Picture out{{256, 192}, std::vector<std::uint8_t>(256 * 192 * 4)};
	const auto background = rgbaOf15(colors[0]);
	for (std::size_t i = 0; i < out.rgba.size(); i += 4) {
		std::copy(background.begin(), background.end(), out.rgba.begin() + static_cast<std::ptrdiff_t>(i));
	}
	drawPart(out, page.back, page.tiles, colors, 0, 24, 0, 0);
	drawPart(out, page.top, page.tiles, colors, 0, page.top.height / 8, 0, 3);
	drawPart(out, page.ring, page.tiles, colors, 0, page.ring.height / 8, 12, 8);
	drawPart(out, page.box, page.tiles, colors, 0, page.box.height / 8, 0, 16);
	drawPart(out, page.bars, page.tiles, colors, 0, 24, 0, 0);
	if (picture != nullptr) {
		putSheet(out, *picture, kDexPictureX + kDexEntryShift, kDexPictureY + kDexEntryShift);
	}

	// Layer 1's words: the height and weight, and the entry, its lines from one x that centres the widest.
	const std::uint16_t ink = color(colors, 2), shadow = color(colors, 1);
	writeLetters(out, art.font, characters(art.words[kHeightWord]), kLabelX, kHeightY, ink, shadow);
	writeLetters(out, art.font, characters(art.words[kWeightWord]), kLabelX, kWeightY, ink, shadow);
	writeLetters(out, art.font, characters(entry.height), kValueX, kHeightY, ink, shadow);
	writeLetters(out, art.font, characters(entry.weight), kValueX, kWeightY, ink, shadow);
	const auto text = entry.caught ? lines(entry.entry) : std::vector<std::vector<std::uint16_t>>{};
	std::int64_t widest = 0;
	for (const auto &line : text) {
		widest = std::max(widest, lettersWidth(art.font, line));
	}
	const std::int64_t left = widest >= 240 ? 8 : 128 - widest / 2;
	for (std::size_t i = 0; i < text.size(); ++i) {
		writeLetters(out, art.font, text[i], left, kEntryY + 16 * static_cast<std::int64_t>(i), ink, shadow);
	}

	// The sprites, the lowest first.
	for (std::size_t i = 0; i < entry.types.size() && entry.caught; ++i) {
		if (i == 1 && entry.types[1] == entry.types[0]) {
			break;
		}
		const auto cell = static_cast<std::size_t>(kTypeCell[entry.types[i]]);
		drawCellAt(out, page.typeCells, cell, page.typeTiles, from(page.spriteColors, kTypeRows), kTypeX[i], kTypeY);
	}
	if (entry.caught) {
		drawCellAt(out, page.footCells, 0, entry.footprint, from(page.spriteColors, kFootRow), kFootX, kFootY);
	}
	drawCellAt(out, page.typeCells, kFrameCell, page.typeTiles, from(page.spriteColors, kTypeRows), kFrameX, kFrameY);
	const std::span<const std::uint16_t> plate = std::span(page.spriteColors.colors).first(16);
	const std::vector<std::uint16_t> category = characters(entry.category);
	writeOutlined(out, art.rowFont, category, kCategoryX + (kCategoryWidth - lettersWidth(art.rowFont, category)) / 2,
				  kCategoryY, plate);
	drawCellAt(out, art.cells, kPlateCell, art.spriteTiles, page.spriteColors, kPlateX, kPlateY);
	writeOutlined(out, art.rowFont, characters(art.words[kTitleWord]), kTitleX, 0,
				  std::span(page.spriteColors.colors).subspan(kTitleRow * 16, 16));
	writeOutlined(out, art.rowFont, digits(entry.number, 3), kPlateX - 64 + 22, kPlateY - 8, plate);
	if (entry.species < art.names.size()) {
		writeOutlined(out, art.rowFont, characters(art.names[entry.species]), kPlateX - 64 + 49, kPlateY - 8, plate);
	}
	if (entry.caught) {
		drawCellAt(out, art.cells, kMarkCell, art.spriteTiles, page.spriteColors, kPlateX - kMarkLeft, kPlateY);
	}
	return out;
}

namespace {

constexpr char kAreaLists[] = "application/zukanlist/zkn_data/zukan_enc_platinum.narc";
constexpr std::uint16_t kAreaTitleWord = 103, kUnknownWord = 35, kMorningWord = 36;
// Member 2's records: an area's x, y, width and height in cells, then its pieces, row by row.
constexpr std::size_t kPlaceRecord = 0x24, kPlacesMember = 2, kAreaNotShown = 10, kMarkerMember = 0, kMarkerRecord = 4;
constexpr std::size_t kMarkerCellsMember = 106, kMarkerTilesMember = 108, kMarkerRows = 2;
constexpr std::int32_t kMarkerX = 92, kMarkerY = 32, kFeebasMarkerY = 14;
constexpr std::uint16_t kFeebas = 349;
// The markers' cells (pokedex-screen.md, Markers), for the first list and the third: a square for kind 0, else a bar,
// Feebas's own bar.
constexpr std::array<std::uint8_t, 2> kSquareCells{2, 3}, kBarCells{0, 1}, kFeebasBarCells{4, 5};
constexpr std::uint8_t kBlinkTop = 16;  // EVA's highest, mid-cycle
// The first hour of the area page's morning, day and night (pokedex-screen.md, Time).
constexpr std::uint8_t kMorningFrom = 4, kDayFrom = 10, kNightFrom = 20;
constexpr std::uint32_t kBlinkStep = 2, kBlinkCycle = 32;
// A lit piece's cell is 5 pixels square from (89, 30); its pieces are the sheet's 5 x 5 blocks along its top.
constexpr std::int32_t kPieceSize = 5, kGridX = 89, kGridY = 30;
constexpr std::uint8_t kPieceRow = 8;
// The edge pieces around lit cells, by the mask of lit neighbours: up 1, down 2, left 4, right 8, and the corners up-left
// 0x10, up-right 0x20, down-left 0x40, down-right 0x80 where neither side next to them is lit (pokedex-screen.md, The
// area page).
constexpr std::array<std::pair<std::uint8_t, std::uint8_t>, 47> kEdgePieces{{
	{0x00, 0}, {0x01, 2}, {0x02, 3}, {0x03, 6}, {0x04, 4}, {0x05, 7}, {0x06, 9}, {0x07, 12}, {0x08, 5}, {0x09, 8},
	{0x0A, 10}, {0x0B, 13}, {0x0C, 11}, {0x0D, 14}, {0x0E, 15}, {0x0F, 16}, {0x10, 17}, {0x12, 42}, {0x18, 46},
	{0x1A, 39}, {0x20, 18}, {0x22, 43}, {0x24, 44}, {0x26, 38}, {0x30, 21}, {0x32, 33}, {0x40, 19}, {0x41, 40},
	{0x48, 47}, {0x49, 37}, {0x50, 22}, {0x58, 35}, {0x60, 24}, {0x70, 27}, {0x80, 20}, {0x81, 41}, {0x84, 45},
	{0x85, 36}, {0x90, 23}, {0xA0, 25}, {0xA4, 34}, {0xB0, 28}, {0xC0, 26}, {0xC1, 32}, {0xD0, 29}, {0xE0, 30},
	{0xF0, 31},
}};
constexpr std::size_t kAreaTextRow = 4, kBannerRows = 2, kBannerCell = 2;
constexpr std::int32_t kBannerX = 160, kBannerY = 96, kTimeY = 32, kTimeWidth = 72;

}  // namespace

Result<DexAreaArt> readDexAreaArt(const fs::Tree &tree, const DexEntryArt &page) {
	auto tiles = member<formats::g2d::Tiles>(tree, 33, formats::g2d::readTiles);
	auto map = member<formats::g2d::Screen>(tree, 64, formats::g2d::readScreen);
	auto frame = member<formats::g2d::Screen>(tree, 57, formats::g2d::readScreen);
	auto bannerTiles = member<formats::g2d::Tiles>(tree, 93, formats::g2d::readTiles);
	auto bannerCells = member<formats::g2d::Cells>(tree, 91, formats::g2d::readCells);
	auto rows = member<formats::g2d::Palettes>(tree, 14, formats::g2d::readPalettes);
	auto routes = member<formats::g2d::Tiles>(tree, 30, formats::g2d::readTiles);
	auto others = member<formats::g2d::Tiles>(tree, 31, formats::g2d::readTiles);
	auto archive = tree.archive(kAreaLists);
	auto places = tree.member(kAreaLists, kPlacesMember);
	auto markerPlaces = tree.member(kAreaLists, kMarkerMember);
	auto markerCells = member<formats::g2d::Cells>(tree, kMarkerCellsMember, formats::g2d::readCells);
	auto markerTiles = member<formats::g2d::Tiles>(tree, kMarkerTilesMember, formats::g2d::readTiles);
	if (!archive || !places || !markerPlaces) {
		return std::unexpected(!archive ? archive.error() : !places ? places.error() : markerPlaces.error());
	}
	std::vector<rom::Bytes> members;
	for (std::size_t i = 0; i < archive->size(); ++i) {
		auto m = archive->member(i);
		if (!m) {
			return std::unexpected(m.error());
		}
		members.push_back(*m);
	}
	auto lists = formats::dex::readAreas(members);
	if (!lists) {
		return std::unexpected(Error{std::string(kAreaLists) + ": " + lists.error().message});
	}
	for (const Error *e : {routes ? nullptr : &routes.error(), others ? nullptr : &others.error(),tiles ? nullptr : &tiles.error(), map ? nullptr : &map.error(), frame ? nullptr : &frame.error(),
						   bannerTiles ? nullptr : &bannerTiles.error(), bannerCells ? nullptr : &bannerCells.error(),
						   rows ? nullptr : &rows.error(), markerCells ? nullptr : &markerCells.error(),
						   markerTiles ? nullptr : &markerTiles.error()}) {
		if (e != nullptr) {
			return std::unexpected(*e);
		}
	}
	if (rows->colors.size() < 5 * 16 || bannerCells->cells.size() <= kBannerCell || markerCells->cells.size() < 6 ||
		page.spriteColors.colors.size() < 7 * 16) {
		return std::unexpected(Error{std::string(kArchive) + ": too few colours or cells for the area page"});
	}
	formats::g2d::Palettes sprites = page.spriteColors;
	std::copy_n(rows->colors.begin(), 5 * 16, sprites.colors.begin() + 2 * 16);
	return DexAreaArt{std::move(*tiles), std::move(*map), std::move(*frame), {std::move(*routes), std::move(*others)},
					  std::move(*bannerTiles), std::move(*bannerCells), std::move(sprites), std::move(*lists),
					  std::move(*places), std::move(*markerCells), std::move(*markerTiles),
					  std::vector<std::uint8_t>(markerPlaces->begin(), markerPlaces->end())};
}

namespace {

// Each area's pieces ORed into the grid at its place.
Result<DexAreaGrid> stamp(const std::vector<std::uint8_t> &places, std::span<const std::uint8_t> areas) {
	DexAreaGrid grid{};
	for (const std::uint8_t a : areas) {
		const std::size_t at = std::size_t{a} * kPlaceRecord;
		if (at + 4 > places.size()) {
			return std::unexpected(Error{std::string(kAreaLists) + ": no place for area " + std::to_string(a)});
		}
		const std::size_t x = places[at], y = places[at + 1], w = places[at + 2], h = places[at + 3];
		if (x + w > kDexAreaCells || y + h > kDexAreaCells || 4 + w * h > kPlaceRecord || at + 4 + w * h > places.size()) {
			return std::unexpected(Error{std::string(kAreaLists) + ": area " + std::to_string(a) + "'s place is past the grid"});
		}
		for (std::size_t r = 0; r < h; ++r) {
			for (std::size_t c = 0; c < w; ++c) {
				grid[y + r][x + c] |= places[at + 4 + r * w + c];
			}
		}
	}
	return grid;
}

// Each empty cell takes the edge piece for its lit neighbours (value 1 only; edge pieces are 2 or more).
void edge(DexAreaGrid &g) {
	const auto lit = [&](std::size_t r, std::size_t c, int dr, int dc) {
		const auto rr = static_cast<std::ptrdiff_t>(r) + dr, cc = static_cast<std::ptrdiff_t>(c) + dc;
		const auto n = static_cast<std::ptrdiff_t>(kDexAreaCells);
		return rr >= 0 && cc >= 0 && rr < n && cc < n && g[static_cast<std::size_t>(rr)][static_cast<std::size_t>(cc)] == 1;
	};
	for (std::size_t r = 0; r < kDexAreaCells; ++r) {
		for (std::size_t c = 0; c < kDexAreaCells; ++c) {
			if (g[r][c] != 0) {
				continue;
			}
			const bool up = lit(r, c, -1, 0), down = lit(r, c, 1, 0), left = lit(r, c, 0, -1), right = lit(r, c, 0, 1);
			unsigned mask = (up ? 1u : 0u) | (down ? 2u : 0u) | (left ? 4u : 0u) | (right ? 8u : 0u);
			mask |= !up && !left && lit(r, c, -1, -1) ? 0x10u : 0u;
			mask |= !up && !right && lit(r, c, -1, 1) ? 0x20u : 0u;
			mask |= !down && !left && lit(r, c, 1, -1) ? 0x40u : 0u;
			mask |= !down && !right && lit(r, c, 1, 1) ? 0x80u : 0u;
			const auto piece = std::ranges::find(kEdgePieces, mask, &std::pair<std::uint8_t, std::uint8_t>::first);
			g[r][c] = piece != kEdgePieces.end() ? piece->second : 0;
		}
	}
}

// Each area's marker: its place's cell scaled to pixels, the kind byte choosing the cell (pokedex-screen.md, Markers).
Result<void> mark(std::vector<DexMarker> &out, const std::vector<std::uint8_t> &places, std::span<const std::uint8_t> areas,
				  bool second, bool feebas) {
	for (const std::uint8_t a : areas) {
		const std::size_t at = std::size_t{a} * kMarkerRecord;
		if (at + 3 > places.size()) {
			return std::unexpected(Error{std::string(kAreaLists) + ": no marker place for area " + std::to_string(a)});
		}
		const bool plain = places[at + 2] == 0;
		const std::size_t list = second ? 1 : 0;
		const std::uint8_t cell = plain ? kSquareCells[list] : feebas ? kFeebasBarCells[list] : kBarCells[list];
		out.push_back({static_cast<std::int16_t>(kMarkerX + kPieceSize * places[at]),
					   static_cast<std::int16_t>((feebas ? kFeebasMarkerY : kMarkerY) + kPieceSize * places[at + 1]), cell});
	}
	return {};
}

std::vector<std::uint8_t> without(std::span<const std::uint8_t> list, std::span<const std::uint8_t> drop) {
	std::vector<std::uint8_t> out;
	for (const std::uint8_t a : list) {
		if (std::ranges::find(drop, a) == drop.end()) {
			out.push_back(a);
		}
	}
	return out;
}

}  // namespace

Result<DexArea> dexArea(const DexAreaArt &area, std::uint16_t species, std::uint8_t time, bool national) {
	if (time > 2 || species < 1 || species >= area.lists[0].size()) {
		return std::unexpected(Error{"the area page: species " + std::to_string(species) + " at time " + std::to_string(time)});
	}
	const std::array<std::uint8_t, 4> groups = sim::dex::areaGroups(time, national);
	std::array<std::span<const std::uint8_t>, 4> lists;
	for (std::size_t i = 0; i < groups.size(); ++i) {
		lists[i] = area.lists[groups[i]][species];
	}
	// The markers' lists drop area 10 (pokedex-screen.md, The area page).
	const std::array<std::uint8_t, 1> hidden{kAreaNotShown};
	const std::vector<std::uint8_t> marked = without(lists[0], hidden), more = without(without(lists[2], lists[0]), hidden);
	const std::vector<std::uint8_t> others = without(lists[3], lists[1]);
	auto routes = stamp(area.places, lists[1]);
	auto rest = stamp(area.places, others);
	if (!routes || !rest) {
		return std::unexpected(!routes ? routes.error() : rest.error());
	}
	edge(*routes);
	edge(*rest);
	DexArea out;
	const bool feebas = species == kFeebas;
	if (auto m = mark(out.markers, area.markerPlaces, marked, false, feebas); !m) {
		return std::unexpected(m.error());
	}
	if (auto m = mark(out.markers, area.markerPlaces, more, true, feebas); !m) {
		return std::unexpected(m.error());
	}
	out.time = time;
	out.grids = {*routes, *rest};
	out.unknown = marked.empty() && more.empty() && lists[1].empty() && others.empty();
	return out;
}

Result<std::uint8_t> dexAreaTime(std::uint8_t hour) {
	if (hour > 23) {
		return std::unexpected(Error{"the area page: hour " + std::to_string(hour)});
	}
	return hour >= kMorningFrom && hour < kDayFrom ? kDexMorning : hour >= kDayFrom && hour < kNightFrom ? kDexDay : kDexNight;
}

void blinkDexArea(DexArea &area, std::uint32_t frames) {
	const std::uint32_t step = frames / kBlinkStep, c = step % kBlinkCycle;
	const bool markersTurn = step / kBlinkCycle % 2 == 1;
	area.blend = static_cast<std::uint8_t>(c <= kBlinkTop ? c : kBlinkCycle - c);
	area.lit = !markersTurn && c != kBlinkCycle - 1;
	area.marked = markersTurn && c != 0;
}

render::Picture dexAreaPicture(const DexArt &art, const DexEntryArt &page, const DexAreaArt &area, const DexArea &shown,
							   const formats::Image *picture) {
	render::Picture out{{256, 192}, std::vector<std::uint8_t>(256 * 192 * 4)};
	const auto background = rgbaOf15(page.colors[0]);
	for (std::size_t i = 0; i < out.rgba.size(); i += 4) {
		std::copy(background.begin(), background.end(), out.rgba.begin() + static_cast<std::ptrdiff_t>(i));
	}
	drawPart(out, area.map, area.tiles, page.colors, 0, 24, 0, 0);
	// The Pokémon and the frame on their own layer: the lit pieces blend only over the map (layer 3).
	render::Picture upper{{256, 192}, std::vector<std::uint8_t>(256 * 192 * 4)};
	if (picture != nullptr) {
		putSheet(upper, *picture, kDexAreaPictureX, kDexAreaPictureY);
	}
	drawPart(upper, area.frame, area.tiles, page.colors, 0, 24, 0, 0);
	for (std::size_t i = 0; i < out.rgba.size(); i += 4) {
		if (upper.rgba[i + 3] != 0) {
			std::copy_n(upper.rgba.begin() + static_cast<std::ptrdiff_t>(i), 4, out.rgba.begin() + static_cast<std::ptrdiff_t>(i));
		}
	}
	const auto pieceAt = [&](std::size_t sheet, std::uint8_t v, std::int32_t x, std::int32_t y) -> std::uint8_t {
		const formats::g2d::Tiles &tiles = area.pieces[sheet];
		const std::int32_t sx = v * kPieceSize + x;
		const auto tile = static_cast<std::size_t>(sx / 8);
		return tile < tiles.count() ? tiles.pixel(tile, static_cast<unsigned>(sx % 8), static_cast<unsigned>(y)) : 0;
	};
	// Layer 1 is one bitmap: the other list's grid first, then the routes' over it; then it blends once.
	std::vector<std::uint8_t> lit(std::size_t{256} * 192, 0);
	for (std::size_t sheet : {std::size_t{1}, std::size_t{0}}) {
		for (std::size_t r = 0; r < kDexAreaCells; ++r) {
			for (std::size_t c = 0; c < kDexAreaCells; ++c) {
				const std::uint8_t v = shown.grids[sheet][r][c];
				for (std::int32_t y = 0; v != 0 && y < kPieceSize; ++y) {
					for (std::int32_t x = 0; x < kPieceSize; ++x) {
						if (const std::uint8_t p = pieceAt(sheet, v, x, y); p != 0) {
							lit[static_cast<std::size_t>(kGridY + kPieceSize * static_cast<std::int32_t>(r) + y) * 256 +
								static_cast<std::size_t>(kGridX + kPieceSize * static_cast<std::int32_t>(c) + x)] = p;
						}
					}
				}
			}
		}
	}
	// Over the map (the second target) a pixel blends at EVA with EVB 16; elsewhere it is drawn as it is.
	const auto blend = [&](std::size_t px, const std::array<std::uint8_t, 4> &top) {
		const std::size_t i = px * 4;
		const bool overMap = upper.rgba[i + 3] == 0;
		for (std::size_t k = 0; k < 3; ++k) {
			const unsigned a = top[k] >> 3u, b = out.rgba[i + k] >> 3u;
			const unsigned five = overMap ? std::min(31u, (a * shown.blend + b * 16u) >> 4u) : a;
			out.rgba[i + k] = static_cast<std::uint8_t>(five << 3 | five >> 2);
		}
	};
	for (std::size_t px = 0; px < lit.size() && shown.lit && shown.blend > 0; ++px) {
		if (lit[px] != 0) {
			blend(px, rgbaOf15(page.colors[std::size_t{kPieceRow} * 16 + lit[px]]));
		}
	}
	// The markers are semi-transparent sprites: they blend as the lit pieces do.
	if (shown.marked) {
		render::Picture marks{{256, 192}, std::vector<std::uint8_t>(256 * 192 * 4)};
		const formats::g2d::Palettes colors = from(area.spriteColors, kMarkerRows);
		for (const DexMarker &m : shown.markers) {
			drawCellAt(marks, area.markerCells, m.cell, area.markerTiles, colors, m.x, m.y);
		}
		for (std::size_t px = 0; px < lit.size(); ++px) {
			if (marks.rgba[px * 4 + 3] != 0) {
				std::array<std::uint8_t, 4> top{};
				std::copy_n(marks.rgba.begin() + static_cast<std::ptrdiff_t>(px * 4), 4, top.begin());
				blend(px, top);
			}
		}
	}

	const std::span<const std::uint16_t> text = std::span(area.spriteColors.colors).subspan(kAreaTextRow * 16, 16);
	const std::vector<std::uint16_t> time = characters(art.words[kMorningWord + std::min<std::uint8_t>(shown.time, 2)]);
	writeOutlined(out, art.rowFont, time, (kTimeWidth - lettersWidth(art.rowFont, time)) / 2 + 8, kTimeY, text);
	if (shown.unknown) {
		drawCellAt(out, area.bannerCells, kBannerCell, area.bannerTiles, from(area.spriteColors, kBannerRows), kBannerX,
				   kBannerY);
		const std::vector<std::uint16_t> unknown = characters(art.words[kUnknownWord]);
		writeOutlined(out, art.rowFont, unknown, kBannerX - lettersWidth(art.rowFont, unknown) / 2, kBannerY - 8, text);
	}
	writeOutlined(out, art.rowFont, characters(art.words[kAreaTitleWord]), kTitleX, 0,
				  std::span(page.spriteColors.colors).subspan(kTitleRow * 16, 16));
	return out;
}

}  // namespace pt::apps
