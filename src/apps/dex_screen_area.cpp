#include "apps/dex_screen.h"

#include <algorithm>
#include <string>

#include "apps/dex_screen_parts.h"
#include "apps/menu_draw.h"
#include "formats/species.h"

namespace pt::apps {

using namespace dex_parts;

namespace {

constexpr char kAreaLists[] = "application/zukanlist/zkn_data/zukan_enc_platinum.narc";

constexpr std::uint16_t kAreaTitleWord = 103, kUnknownWord = 35, kMorningWord = 36;

// Member 2's records: an area's x, y, width and height in cells, then its pieces, row by row.
constexpr std::size_t kPlaceRecord = 0x24, kPlacesMember = 2, kAreaNotShown = 10, kMarkerMember = 0, kMarkerRecord = 4;

constexpr std::size_t kMarkerRows = 2, kPlaceHeader = 4, kMarkerKind = 2;

constexpr std::int32_t kMarkerX = 92, kMarkerY = 32, kFeebasMarkerY = 14;

constexpr std::uint16_t kFeebas = 349;

// The markers' cells (pokedex-screen.md, Markers), for the first list and the third: a square for kind 0, else a bar,
// Feebas's own bar.
constexpr std::array<std::uint8_t, 2> kSquareCells{2, 3}, kBarCells{0, 1}, kFeebasBarCells{4, 5};

constexpr std::size_t kMarkerCellCount = kFeebasBarCells[1] + 1u;

// The area page's colour rows from zukan.narc member 14, over the entry page's sprite rows from kAreaRowFirst.
constexpr std::size_t kAreaRowFirst = 2, kAreaRowCount = 5;

constexpr std::uint8_t kHoursInDay = 24;

// A neighbour's bit in an empty cell's mask, for choosing its edge piece.
enum EdgeBit : unsigned {
	kUp = 0x01, kDown = 0x02, kLeft = 0x04, kRight = 0x08, kUpLeft = 0x10, kUpRight = 0x20, kDownLeft = 0x40, kDownRight = 0x80,
};

constexpr std::int32_t kTimeX = 8, kBannerTextUp = 8;

constexpr std::uint8_t kBlinkTop = 16;  // EVA's highest, mid-cycle
// The first hour of the area page's morning, day and night (pokedex-screen.md, Time).
constexpr std::uint8_t kMorningFrom = 4, kDayFrom = 10, kNightFrom = 20;

constexpr std::uint32_t kBlinkStep = 2, kBlinkCycle = 32;

// A lit piece's cell is 5 pixels square from (89, 30); its pieces are the sheet's 5 x 5 blocks along its top.
constexpr std::int32_t kPieceSize = 5, kGridX = 89, kGridY = 30;

constexpr std::uint8_t kPieceRow = 8;

// The edge pieces around lit cells, by the mask of lit neighbours: up 1, down 2, left 4, right 8, and the corners
// up-left 0x10, up-right 0x20, down-left 0x40, down-right 0x80 where neither side next to them is lit
// (pokedex-screen.md, The area page).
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

// Each area's pieces ORed into the grid at its place.
Result<DexAreaGrid> stamp(const std::vector<std::uint8_t> &places, std::span<const std::uint8_t> areas) {
	DexAreaGrid grid{};
	for (const std::uint8_t a : areas) {
		const std::size_t at = std::size_t{a} * kPlaceRecord;
		if (at + kPlaceHeader > places.size()) {
			return std::unexpected(Error{std::string(kAreaLists) + ": no place for area " + std::to_string(a)});
		}
		const std::size_t x = places[at], y = places[at + 1], w = places[at + 2], h = places[at + 3];
		if (x + w > kDexAreaCells || y + h > kDexAreaCells || kPlaceHeader + w * h > kPlaceRecord || at + kPlaceHeader + w * h > places.size()) {
			return std::unexpected(Error{std::string(kAreaLists) + ": area " + std::to_string(a) + "'s place is past the grid"});
		}
		for (std::size_t r = 0; r < h; ++r) {
			for (std::size_t c = 0; c < w; ++c) {
				grid[y + r][x + c] |= places[at + kPlaceHeader + r * w + c];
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
			unsigned mask = (up ? kUp : 0u) | (down ? kDown : 0u) | (left ? kLeft : 0u) | (right ? kRight : 0u);
			mask |= !up && !left && lit(r, c, -1, -1) ? kUpLeft : 0u;
			mask |= !up && !right && lit(r, c, -1, 1) ? kUpRight : 0u;
			mask |= !down && !left && lit(r, c, 1, -1) ? kDownLeft : 0u;
			mask |= !down && !right && lit(r, c, 1, 1) ? kDownRight : 0u;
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
		if (at + kMarkerKind >= places.size()) {
			return std::unexpected(Error{std::string(kAreaLists) + ": no marker place for area " + std::to_string(a)});
		}
		const bool plain = places[at + kMarkerKind] == 0;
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

Result<DexAreaArt> readDexAreaArt(const fs::Tree &tree, const DexEntryArt &page) {
	auto tiles = member<formats::g2d::Tiles>(tree, kEntryTiles, formats::g2d::readTiles);
	auto map = member<formats::g2d::Screen>(tree, kAreaMap, formats::g2d::readScreen);
	auto frame = member<formats::g2d::Screen>(tree, kEntryBars, formats::g2d::readScreen);
	auto bannerTiles = member<formats::g2d::Tiles>(tree, kBannerTiles, formats::g2d::readTiles);
	auto bannerCells = member<formats::g2d::Cells>(tree, kBannerCells, formats::g2d::readCells);
	auto rows = member<formats::g2d::Palettes>(tree, kAreaColors, formats::g2d::readPalettes);
	auto routes = member<formats::g2d::Tiles>(tree, kRouteSheet, formats::g2d::readTiles);
	auto others = member<formats::g2d::Tiles>(tree, kOtherSheet, formats::g2d::readTiles);
	auto archive = tree.archive(kAreaLists);
	auto places = tree.member(kAreaLists, kPlacesMember);
	auto markerPlaces = tree.member(kAreaLists, kMarkerMember);
	auto markerCells = member<formats::g2d::Cells>(tree, kMarkerCells, formats::g2d::readCells);
	auto markerTiles = member<formats::g2d::Tiles>(tree, kMarkerTiles, formats::g2d::readTiles);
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
	if (rows->colors.size() < kAreaRowCount * kRowColors || bannerCells->cells.size() <= kBannerCell ||
		markerCells->cells.size() < kMarkerCellCount || page.spriteColors.colors.size() < (kAreaRowFirst + kAreaRowCount) * kRowColors) {
		return std::unexpected(Error{std::string(kArchive) + ": too few colours or cells for the area page"});
	}
	formats::g2d::Palettes sprites = page.spriteColors;
	std::copy_n(rows->colors.begin(), kAreaRowCount * kRowColors,
				sprites.colors.begin() + static_cast<std::ptrdiff_t>(kAreaRowFirst * kRowColors));
	return DexAreaArt{std::move(*tiles), std::move(*map), std::move(*frame), {std::move(*routes), std::move(*others)},
					  std::move(*bannerTiles), std::move(*bannerCells), std::move(sprites), std::move(*lists),
					  std::move(*places), std::move(*markerCells), std::move(*markerTiles),
					  std::vector<std::uint8_t>(markerPlaces->begin(), markerPlaces->end())};
}

Result<DexArea> dexArea(const DexAreaArt &area, std::uint16_t species, std::uint8_t time, bool national) {
	if (time > kDexNight || species < 1 || species >= area.lists[0].size()) {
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
	if (hour >= kHoursInDay) {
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
	render::Picture out = filled(page.colors[0]);
	drawPart(out, area.map, area.tiles, page.colors, 0, kScreenRows, 0, 0);
	// The Pokémon and the frame on their own layer: the lit pieces blend only over the map (layer 3).
	render::Picture upper = clearScreen();
	if (picture != nullptr) {
		pasteOpaque(upper, picture->rgba, picture->width, picture->height, kDexAreaPictureX, kDexAreaPictureY);
	}
	drawPart(upper, area.frame, area.tiles, page.colors, 0, kScreenRows, 0, 0);
	pasteOpaque(out, upper, 0, 0);
	const auto pieceAt = [&](std::size_t sheet, std::uint8_t v, std::int32_t x, std::int32_t y) -> std::uint8_t {
		const formats::g2d::Tiles &tiles = area.pieces[sheet];
		const std::int32_t sx = v * kPieceSize + x;
		const auto tile = static_cast<std::size_t>(sx / std::int32_t{kTileSize});
		return tile < tiles.count() ? tiles.pixel(tile, static_cast<unsigned>(sx % std::int32_t{kTileSize}), static_cast<unsigned>(y)) : 0;
	};
	// Layer 1 is one bitmap: the other list's grid first, then the routes' over it; then it blends once.
	std::vector<std::uint8_t> lit(std::size_t{kScreenWidth} * kScreenHeight, 0);
	for (std::size_t sheet : {std::size_t{1}, std::size_t{0}}) {
		for (std::size_t r = 0; r < kDexAreaCells; ++r) {
			for (std::size_t c = 0; c < kDexAreaCells; ++c) {
				const std::uint8_t v = shown.grids[sheet][r][c];
				for (std::int32_t y = 0; v != 0 && y < kPieceSize; ++y) {
					for (std::int32_t x = 0; x < kPieceSize; ++x) {
						if (const std::uint8_t p = pieceAt(sheet, v, x, y); p != 0) {
							lit[static_cast<std::size_t>(kGridY + kPieceSize * static_cast<std::int32_t>(r) + y) * kScreenWidth +
								static_cast<std::size_t>(kGridX + kPieceSize * static_cast<std::int32_t>(c) + x)] = p;
						}
					}
				}
			}
		}
	}
	// Over the map (the second target) a pixel blends at EVA with EVB 16; elsewhere it is drawn as it is.
	const auto blend = [&](std::size_t px, const std::array<std::uint8_t, render::kRgbaBytes> &top) {
		const std::size_t i = px * render::kRgbaBytes;
		const bool overMap = upper.rgba[i + render::kAlpha] == 0;
		for (std::size_t k = 0; k < render::kColorChannels; ++k) {
			const unsigned a = narrow8(top[k]), b = narrow8(out.rgba[i + k]);
			const unsigned five = overMap ? std::min(unsigned{kChannelMask}, (a * shown.blend + b * kBlendFull) / kBlendFull) : a;
			out.rgba[i + k] = widen5(five);
		}
	};
	for (std::size_t px = 0; px < lit.size() && shown.lit && shown.blend > 0; ++px) {
		if (lit[px] != 0) {
			blend(px, rgbaOf15(page.colors[std::size_t{kPieceRow} * kRowColors + lit[px]]));
		}
	}
	// The markers are semi-transparent sprites: they blend as the lit pieces do.
	if (shown.marked) {
		render::Picture marks = clearScreen();
		const formats::g2d::Palettes colors = from(area.spriteColors, kMarkerRows);
		for (const DexMarker &m : shown.markers) {
			drawCellAt(marks, area.markerCells, m.cell, area.markerTiles, colors, m.x, m.y);
		}
		for (std::size_t px = 0; px < lit.size(); ++px) {
			if (marks.rgba[px * render::kRgbaBytes + render::kAlpha] != 0) {
				std::array<std::uint8_t, render::kRgbaBytes> top{};
				std::copy_n(marks.rgba.begin() + static_cast<std::ptrdiff_t>(px * render::kRgbaBytes), render::kRgbaBytes, top.begin());
				blend(px, top);
			}
		}
	}

	const std::span<const std::uint16_t> text = std::span(area.spriteColors.colors).subspan(kAreaTextRow * kRowColors, kRowColors);
	const std::vector<std::uint16_t> time = characters(art.words[kMorningWord + std::min(shown.time, kDexNight)]);
	writeOutlined(out, art.rowFont, time, (kTimeWidth - lettersWidth(art.rowFont, time)) / 2 + kTimeX, kTimeY, text);
	if (shown.unknown) {
		drawCellAt(out, area.bannerCells, kBannerCell, area.bannerTiles, from(area.spriteColors, kBannerRows), kBannerX,
				   kBannerY);
		const std::vector<std::uint16_t> unknown = characters(art.words[kUnknownWord]);
		writeOutlined(out, art.rowFont, unknown, kBannerX - lettersWidth(art.rowFont, unknown) / 2, kBannerY - kBannerTextUp, text);
	}
	writeOutlined(out, art.rowFont, characters(art.words[kAreaTitleWord]), kTitleX, 0,
				  std::span(page.spriteColors.colors).subspan(kTitleRow * kRowColors, kRowColors));
	return out;
}

}  // namespace pt::apps
