// The Pokétch's dowsing machine and berry searcher (docs/design/poketch.md, The panel): they show what the field
// gives them and keep nothing.

#include <algorithm>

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

}  // namespace

AppPanel dowsingPanel() { return {dowsing, kDowseGrid, dowsingPress, stepButtons}; }
AppPanel berrySearcherPanel() { return {berrySearcher, {}, nullptr, nullptr}; }

}  // namespace pt::apps::poketch_parts
