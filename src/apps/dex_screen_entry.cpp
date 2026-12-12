#include "apps/dex_screen.h"

#include <algorithm>
#include <string>

#include "apps/dex_screen_parts.h"
#include "apps/menu_draw.h"
#include "formats/species.h"

namespace pt::apps {

using namespace dex_parts;

namespace {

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
	auto colors = member<formats::g2d::Palettes>(tree, kEntryColors, formats::g2d::readPalettes);
	auto tiles = member<formats::g2d::Tiles>(tree, kEntryTiles, formats::g2d::readTiles);
	auto back = member<formats::g2d::Screen>(tree, kEntryBack, formats::g2d::readScreen);
	auto top = member<formats::g2d::Screen>(tree, kEntryTop, formats::g2d::readScreen);
	auto ring = member<formats::g2d::Screen>(tree, kEntryRing, formats::g2d::readScreen);
	auto box = member<formats::g2d::Screen>(tree, kEntryBox, formats::g2d::readScreen);
	auto bars = member<formats::g2d::Screen>(tree, kEntryBars, formats::g2d::readScreen);
	auto national = member<formats::g2d::Palettes>(tree, kNationalColors, formats::g2d::readPalettes);
	if (!national || national->colors.size() < kRowColors) {
		return std::unexpected(national ? Error{std::string(kArchive) + " member " + std::to_string(kNationalColors) + ": no colours"}
										: national.error());
	}
	auto list = member<formats::g2d::Palettes>(tree, kListSpriteColors, formats::g2d::readPalettes);
	auto title = member<formats::g2d::Palettes>(tree, kTitleColors, formats::g2d::readPalettes);
	auto types = member<formats::g2d::Palettes>(tree, kTypeColors, formats::g2d::readPalettes);
	auto foot = footMember<formats::g2d::Palettes>(tree, kFootColors, formats::g2d::readPalettes);
	auto typeTiles = member<formats::g2d::Tiles>(tree, kTypeTiles, formats::g2d::readTiles);
	auto typeCells = member<formats::g2d::Cells>(tree, kTypeCells, formats::g2d::readCells);
	auto footCells = footMember<formats::g2d::Cells>(tree, kFootCells, formats::g2d::readCells);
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
	if (list->colors.size() < kListRows * kRowColors || title->colors.size() < kRowColors ||
		types->colors.size() < kTypeColorRows * kRowColors || foot->colors.size() < kRowColors || colors->colors.size() < kRowColors || typeCells->cells.size() <= kFrameCell ||
		footCells->cells.empty()) {
		return std::unexpected(Error{std::string(kArchive) + ": too few colours or cells for the entry page"});
	}
	// Hardware rows 0-12 as the page loads them: colours 3's row 0, 12, 13's five rows, the footprints', 3's rows 7-11.
	formats::g2d::Palettes sprites = *list;
	const auto rows = [](const std::vector<std::uint16_t> &c, std::size_t first, std::size_t count) {
		return std::span(c).subspan(first * kRowColors, count * kRowColors);
	};
	sprites.colors.clear();
	for (const auto part : {rows(list->colors, 0, 1), rows(title->colors, 0, 1), rows(types->colors, 0, kTypeColorRows),
							rows(foot->colors, 0, 1), rows(list->colors, kListUpperRow, kListUpperRows)}) {
		sprites.colors.insert(sprites.colors.end(), part.begin(), part.end());
	}
	return DexEntryArt{std::move(colors->colors), std::move(*tiles), std::move(*back), std::move(*top), std::move(*ring),
					   std::move(*box), std::move(*bars),
					   std::vector<std::uint16_t>(national->colors.begin(), national->colors.begin() + kRowColors), std::move(sprites), std::move(*typeTiles), std::move(*typeCells),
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
	auto footprint = footMember<formats::g2d::Tiles>(tree, std::size_t{species} + kFootTilesBefore, formats::g2d::readTiles);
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
	render::Picture out = filled(colors[0]);
	drawPart(out, page.back, page.tiles, colors, 0, kScreenRows, 0, 0);
	drawPart(out, page.top, page.tiles, colors, 0, page.top.height / kTileSize, kTopAt[0], kTopAt[1]);
	drawPart(out, page.ring, page.tiles, colors, 0, page.ring.height / kTileSize, kRingAt[0], kRingAt[1]);
	drawPart(out, page.box, page.tiles, colors, 0, page.box.height / kTileSize, kBoxAt[0], kBoxAt[1]);
	drawPart(out, page.bars, page.tiles, colors, 0, kScreenRows, 0, 0);
	if (picture != nullptr) {
		pasteOpaque(out, picture->rgba, picture->width, picture->height, kDexPictureX + kDexEntryShift,
					kDexPictureY + kDexEntryShift);
	}

	// Layer 1's words: the height and weight, and the entry, its lines from one x that centres the widest.
	const std::uint16_t ink = color(colors, kInkColor), shadow = color(colors, kShadowColor);
	writeLetters(out, art.font, characters(art.words[kHeightWord]), kLabelX, kHeightY, ink, shadow);
	writeLetters(out, art.font, characters(art.words[kWeightWord]), kLabelX, kWeightY, ink, shadow);
	writeLetters(out, art.font, characters(entry.height), kValueX, kHeightY, ink, shadow);
	writeLetters(out, art.font, characters(entry.weight), kValueX, kWeightY, ink, shadow);
	const auto text = entry.caught ? lines(entry.entry) : std::vector<std::vector<std::uint16_t>>{};
	std::int64_t widest = 0;
	for (const auto &line : text) {
		widest = std::max(widest, lettersWidth(art.font, line));
	}
	const std::int64_t left = widest >= kEntryWidest ? kEntryLeft : std::int64_t{kScreenWidth / 2} - widest / 2;
	for (std::size_t i = 0; i < text.size(); ++i) {
		writeLetters(out, art.font, text[i], left, kEntryY + kLineHeight * static_cast<std::int64_t>(i), ink, shadow);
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
		drawCellAt(out, page.footCells, kFootCell, entry.footprint, from(page.spriteColors, kFootRow), kFootX, kFootY);
	}
	drawCellAt(out, page.typeCells, kFrameCell, page.typeTiles, from(page.spriteColors, kTypeRows), kFrameX, kFrameY);
	const std::span<const std::uint16_t> plate = std::span(page.spriteColors.colors).first(kRowColors);
	const std::vector<std::uint16_t> category = characters(entry.category);
	writeOutlined(out, art.rowFont, category, kCategoryX + (kCategoryWidth - lettersWidth(art.rowFont, category)) / 2,
				  kCategoryY, plate);
	drawCellAt(out, art.cells, kPlateCell, art.spriteTiles, page.spriteColors, kPlateX, kPlateY);
	writeOutlined(out, art.rowFont, characters(art.words[kTitleWord]), kTitleX, 0,
				  std::span(page.spriteColors.colors).subspan(kTitleRow * kRowColors, kRowColors));
	writeOutlined(out, art.rowFont, digits(entry.number, kNumberDigits), kPlateX - kRowWordsLeft + kRowNumberX, kPlateY - kRowWordsUp,
				  plate);
	if (entry.species < art.names.size()) {
		writeOutlined(out, art.rowFont, characters(art.names[entry.species]), kPlateX - kRowWordsLeft + kRowNameX,
					  kPlateY - kRowWordsUp, plate);
	}
	if (entry.caught) {
		drawCellAt(out, art.cells, kMarkCell, art.spriteTiles, page.spriteColors, kPlateX - kMarkLeft, kPlateY);
	}
	return out;
}

}  // namespace pt::apps
