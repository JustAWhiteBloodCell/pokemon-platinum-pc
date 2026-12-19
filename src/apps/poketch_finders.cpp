// The Pokétch's dowsing machine and berry searcher, which show what the field gives them and keep nothing, and the
// color changer (docs/design/poketch.md, The panel).

#include <algorithm>

#include "apps/menu_draw.h"
#include "apps/poketch_parts.h"

namespace pt::apps::poketch_parts {

namespace {

// The dowsing machine: the tiles around the player as a grid, the player in its middle; a touch marks the hidden
// items within reach of it, at most kDowseShown.
constexpr int kDowseColumns = kDowseRight - kDowseLeft + 1, kDowseRows = kDowseBottom - kDowseTop + 1, kTileSize = 5;
constexpr Buttons kDowseGrid{kDowseColumns, kDowseRows, kFaceLeft + (kFaceWidth - kDowseColumns * kTileSize) / 2,
							 kFaceTop + 8, kTileSize, kTileSize, 0};
constexpr int kPlayerTile = -kDowseTop * kDowseColumns - kDowseLeft;

// The items a touch on grid tile `touched` reaches, nearest kept first in the field's order.
std::vector<HiddenItem> reached(const std::vector<HiddenItem> &items, int touched) {
	const int tx = touched % kDowseColumns + kDowseLeft, tz = touched / kDowseColumns + kDowseTop;
	std::vector<HiddenItem> out;
	for (const HiddenItem &item : items) {
		const int dx = (item.dx - tx) * kDowsePixelsPerTile, dz = (item.dz - tz) * kDowsePixelsPerTile;
		const int reach = kDowseReach[std::min<std::size_t>(item.size, kDowseReach.size() - 1)];
		if (dx * dx + dz * dz <= reach * reach && out.size() < kDowseShown) {
			out.push_back(item);
		}
	}
	return out;
}

void dowsing(render::Picture &out, const formats::Font &, const PoketchScreen &screen, const script::watch::Watch &,
			 const PoketchText &text) {
	fill(out, kDowseGrid.left, kDowseGrid.top, kDowseColumns * kTileSize, kDowseRows * kTileSize, kKey);
	const auto tile = [&](int k, std::uint16_t colour, int inset) {
		fill(out, kDowseGrid.x(k) + inset, kDowseGrid.y(k) + inset, kTileSize - 2 * inset, kTileSize - 2 * inset, colour);
	};
	tile(kPlayerTile, kFace, 1);
	if (screen.focused) {
		tile(screen.button, kFocusEdge, 2);
	}
	if (!screen.dowsed) {
		return;
	}
	tile(*screen.dowsed, kFace, 2);
	for (const HiddenItem &item : reached(text.hiddenItems, *screen.dowsed)) {
		tile((item.dz - kDowseTop) * kDowseColumns + item.dx - kDowseLeft, kMark, 0);
	}
}

PoketchAsk dowsingPress(PoketchScreen &screen, int k) {
	screen.dowsed = static_cast<std::uint8_t>(k);
	return {};
}

// The berry searcher: the plots with a ripe berry and the player as points on the face, scaled from the DS's lower
// screen; points that land together are drawn once, at most kRipeShown.
constexpr int kDsWidth = 256, kDsHeight = 192, kDot = 3;

void berrySearcher(render::Picture &out, const formats::Font &, const PoketchScreen &, const script::watch::Watch &,
				   const PoketchText &text) {
	const auto dot = [&](std::array<std::uint8_t, 2> p, std::uint16_t colour) {
		fill(out, kFaceLeft + p[0] * kFaceWidth / kDsWidth - 1, kFaceTop + p[1] * kFaceHeight / kDsHeight - 1, kDot,
			 kDot, colour);
	};
	std::vector<std::array<std::uint8_t, 2>> shown;
	for (const auto &p : text.ripePlots) {
		if (shown.size() < kRipeShown && std::ranges::find(shown, p) == shown.end()) {
			shown.push_back(p);
			dot(p, kMark);
		}
	}
	if (text.playerPoint) {
		dot(*text.playerPoint, kFocusEdge);
	}
}

// The color changer: the eight colour sets as swatches, two rows of four, each its set's first row's colours 1-4 in
// quarters; the one kept is framed. A press asks the game to keep that one.
constexpr int kSwatch = 16, kSwatchGap = 4;
constexpr Buttons kSwatches{4, 2, kFaceLeft + (kFaceWidth - 4 * kSwatch - 3 * kSwatchGap) / 2, kFaceTop + 24, kSwatch,
							kSwatch, kSwatchGap};

void colorChanger(render::Picture &out, const formats::Font &font, const PoketchScreen &screen,
				  const script::watch::Watch &watch, const PoketchText &text) {
	constexpr int kHalf = kSwatch / 2, kFrame = 2;
	for (int k = 0; k < kSwatches.count(); ++k) {
		const int x = kSwatches.x(k), y = kSwatches.y(k);
		if (k == watch.colour) {
			fill(out, x - kFrame, y - kFrame, kSwatch + 2 * kFrame, kSwatch + 2 * kFrame, kMark);
		}
		if (screen.focused && k == screen.button) {
			fill(out, x - 1, y - 1, kSwatch + 2, kSwatch + 2, kFocusEdge);
		}
		if (text.art == nullptr) {
			fill(out, x, y, kSwatch, kSwatch, kKey);
			writeLetters(out, font, numberCodes(static_cast<std::uint32_t>(k + 1)), x + 4, y, kMark, kKey);
			continue;
		}
		const auto &set = text.art->colorSets[static_cast<std::size_t>(k)];
		for (int q = 0; q < 4; ++q) {
			fill(out, x + q % 2 * kHalf, y + q / 2 * kHalf, kHalf, kHalf, set[static_cast<std::size_t>(q + 1)]);
		}
	}
}

PoketchAsk colourPress(PoketchScreen &, int k) { return {.colour = static_cast<std::uint8_t>(k + 1)}; }

}  // namespace

AppPanel colorChangerPanel() { return {colorChanger, kSwatches, colourPress, stepButtons}; }
AppPanel dowsingPanel() { return {dowsing, kDowseGrid, dowsingPress, stepButtons}; }
AppPanel berrySearcherPanel() { return {berrySearcher, {}, nullptr, nullptr}; }

}  // namespace pt::apps::poketch_parts
