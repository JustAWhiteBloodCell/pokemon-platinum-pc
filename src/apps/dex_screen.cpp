#include "apps/dex_screen.h"

#include <algorithm>
#include <cstdlib>
#include <string>

#include "apps/dex_screen_parts.h"
#include "apps/menu_draw.h"
#include "apps/pointing.h"
#include "formats/species.h"

namespace pt::apps {

using namespace dex_parts;

Result<DexArt> readDexArt(const fs::Tree &tree) {
	auto colors = member<formats::g2d::Palettes>(tree, kListColors, formats::g2d::readPalettes);
	auto tiles = member<formats::g2d::Tiles>(tree, kListTiles, formats::g2d::readTiles);
	auto back = member<formats::g2d::Screen>(tree, kListBack, formats::g2d::readScreen);
	auto inset = member<formats::g2d::Screen>(tree, kListInset, formats::g2d::readScreen);
	auto bars = member<formats::g2d::Screen>(tree, kListBars, formats::g2d::readScreen);
	auto nationalBars = member<formats::g2d::Screen>(tree, kNationalBars, formats::g2d::readScreen);
	if (!nationalBars) {
		return std::unexpected(nationalBars.error());
	}
	auto spriteColors = member<formats::g2d::Palettes>(tree, kListSpriteColors, formats::g2d::readPalettes);
	auto cells = member<formats::g2d::Cells>(tree, kListCells, formats::g2d::readCells);
	auto spriteTiles = member<formats::g2d::Tiles>(tree, kListSpriteTiles, formats::g2d::readTiles);
	auto unknownCells = member<formats::g2d::Cells>(tree, kUnknownCells, formats::g2d::readCells);
	auto unknownTiles = member<formats::g2d::Tiles>(tree, kUnknownTiles, formats::g2d::readTiles);
	if (!unknownCells || !unknownTiles) {
		return std::unexpected(!unknownCells ? unknownCells.error() : unknownTiles.error());
	}
	if (unknownCells->cells.empty()) {
		return std::unexpected(Error{std::string(kArchive) + " member " + std::to_string(kUnknownCells) + ": no cells"});
	}
	if (!colors || !tiles || !back || !inset || !bars || !spriteColors || !cells || !spriteTiles) {
		return std::unexpected(!colors ? colors.error() : !tiles ? tiles.error() : !back ? back.error() : !inset ? inset.error()
							   : !bars ? bars.error() : !spriteColors ? spriteColors.error() : !cells ? cells.error()
																	  : spriteTiles.error());
	}
	if (cells->cells.size() <= kKnobCell || spriteColors->colors.size() < kRowColors * kListSpriteRows || colors->colors.size() < kRowColors) {
		return std::unexpected(Error{std::string(kArchive) + ": too few cells or colours for the list page"});
	}
	auto fontFile = tree.member(kFontArchive, kMessageFont);
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(Error{fontFile.error().message});
	auto rowFontFile = tree.member(kFontArchive, kRowFont);
	auto rowFont = rowFontFile ? formats::readFont(*rowFontFile) : std::unexpected(Error{rowFontFile.error().message});
	if (!font || !rowFont) {
		return std::unexpected(Error{"the Pokédex's fonts: " + (!font ? font.error() : rowFont.error()).message});
	}
	auto words = bank(tree, kDexWordsBank, font->glyphs.size(), kWordsNeeded);
	auto names = bank(tree, kDexNamesBank, font->glyphs.size(), formats::dex::speciesCount + 1);
	auto regionalFile = tree.member("poketool/pl_pokezukan.narc", kRegionalMember);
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

input::Actions pointedDex(DexScreen &screen, input::Actions pressed, const input::Pointer &pointer) {
	using input::Action;
	const auto at = pointing::pixel(pointer);
	if (!pointer.clicked || !at) {
		return pressed;
	}
	if (screen.entry) {
		constexpr int kHalf = 128;  // the right half pages on, the left half back
		return pointing::with(pressed, (*at)[0] >= kHalf ? Action::Right : Action::Left);
	}
	// The rows lie right of the picture: the row whose centre is nearest the click, by height (kDexRowY).
	constexpr int kRowsLeft = 108;
	if ((*at)[0] < kRowsLeft) {
		return pressed;
	}
	std::uint8_t nearest = 0;
	for (std::uint8_t r = 1; r < kDexRowsShown; ++r) {
		if (std::abs((*at)[1] - kDexRowY[r + 1u]) < std::abs((*at)[1] - kDexRowY[nearest + 1u])) {
			nearest = r;
		}
	}
	if (nearest == kDexCentre) {
		return pointing::with(pressed, Action::Confirm);
	}
	const auto count = static_cast<int>(screen.listing.rows.size());
	const int to = std::clamp(static_cast<int>(screen.cursor) + nearest - kDexCentre, 0, std::max(count - 1, 0));
	screen.cursor = static_cast<std::uint16_t>(to);
	return pressed;
}

void stepDexScreen(DexScreen &screen, const input::Actions &pressed) {
	using input::Action;
	if (screen.entry) {
		if (input::has(pressed, Action::Cancel)) {
			screen.entry = screen.area = screen.cry = screen.size = screen.weight = screen.forms = false;
		} else if (screen.forms) {
			screen.forms = !input::has(pressed, Action::Left);
			screen.form += input::has(pressed, Action::Right) || input::has(pressed, Action::Confirm) ? 1u : 0u;
		} else if (screen.weight) {
			screen.forms = screen.formsGiven && input::has(pressed, Action::Right);
			screen.form = 0;
			screen.weight = !input::has(pressed, Action::Left);
			++screen.weightFrames;
		} else if (screen.size) {
			screen.size = !input::has(pressed, Action::Left);
			screen.weight = input::has(pressed, Action::Right);
			screen.weightFrames = 0;
		} else if (screen.cry) {
			screen.cry = !input::has(pressed, Action::Left);
			screen.size = input::has(pressed, Action::Right);
		} else if (screen.area) {
			screen.cry = input::has(pressed, Action::Right);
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

render::Picture dexListPicture(const DexArt &art, const DexScreen &screen, const formats::Image *picture) {
	render::Picture out = filled(art.colors[0]);
	drawPart(out, art.back, art.tiles, art.colors, 0, kScreenRows, 0, 0);
	drawPart(out, art.inset, art.tiles, art.colors, 0, art.inset.height / kTileSize, kInsetAt[0], kInsetAt[1]);
	if (picture != nullptr) {
		pasteOpaque(out, picture->rgba, picture->width, picture->height, kDexPictureX, kDexPictureY);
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
			writeOutlined(out, art.rowFont, digits(dexRowNumber(art, screen, row), kNumberDigits), cx - kRowWordsLeft + kRowNumberX,
						  cy - kRowWordsUp, colors.colors);
			const std::uint16_t species = rows[row] ? screen.listing.entries[*rows[row]].species : 0;
			if (species < art.names.size()) {
				writeOutlined(out, art.rowFont, characters(art.names[species]), cx - kRowWordsLeft + kRowNameX, cy - kRowWordsUp,
							  colors.colors);
			}
			if (rows[row] && screen.listing.entries[*rows[row]].caught) {
				drawCellAt(out, art.cells, kMarkCell, art.spriteTiles, colors, cx - kMarkLeft, cy);
			}
		}
	}
	if (screen.cursor < rows.size() && !rows[screen.cursor]) {
		drawCellAt(out, art.unknownCells, kUnknownCell, art.unknownTiles, art.spriteColors, kPictureX, kPictureY);
	}
	const std::int32_t knobY = kKnobTop + (rows.size() > 1 ? static_cast<std::int32_t>(screen.cursor * kKnobTravel / rows.size()) : 0);
	drawCellAt(out, art.cells, kKnobCell, art.spriteTiles, fromRow(art.spriteColors, kCentrePalette), kKnobX, knobY);

	const formats::g2d::Screen &bars = screen.national ? art.nationalBars : art.bars;
	drawPart(out, bars, art.tiles, art.colors, kTopBarRow, kTopBarRows, 0, 0);
	drawPart(out, bars, art.tiles, art.colors, 0, kBottomBarRows, 0, kBottomBarAt);

	const std::uint16_t ink = color(art.colors, kInkColor), shadow = color(art.colors, kShadowColor);
	writeLetters(out, art.font, characters(art.words[kDexSeenWord]), kSeenAt[0], kSeenAt[1], ink, shadow);
	writeLetters(out, art.font, characters(art.words[kDexCaughtWord]), kCaughtAt[0], kCaughtAt[1], ink, shadow);
	writeLetters(out, art.font, digits(static_cast<unsigned>(screen.listing.entries.size()), kNumberDigits), kSeenCountAt[0],
				 kSeenCountAt[1], ink, shadow);
	writeLetters(out, art.font, digits(static_cast<unsigned>(screen.listing.caught()), kNumberDigits), kCaughtCountAt[0],
				 kCaughtCountAt[1], ink, shadow);
	return out;
}

}  // namespace pt::apps
