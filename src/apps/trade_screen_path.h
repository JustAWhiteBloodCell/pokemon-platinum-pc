#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "formats/g2d.h"
#include "fs/tree.h"
#include "render/types.h"
#include "rom/rom.h"

// The trade demo's phase 1 (docs/re/trade.md, Phase 1's backdrop): the drawn DS the ball travels away over. Its map (BG2) zooms
// in, the light under it (BG3) shows the waves, and after the screens swap the map scrolls.
namespace pt::apps {

struct TradePathArt {
	formats::g2d::Tiles mapTiles;    // member 2, 256 colours
	formats::g2d::Screen map;        // member 0, affine, 1024 x 1024
	formats::g2d::Screen finale;     // member 1, phase 5's map, the same size
	formats::g2d::Tiles lightTiles;  // member 5, 256 colours
	formats::g2d::Screen light;      // member 4, extended affine, 256 x 256
	formats::g2d::Palettes colors;   // member 3
	formats::g2d::Cells streakCells;     // member 11: cell 0 a streak's upper half, 1 its lower
	formats::g2d::Tiles streakTiles;     // member 13
	formats::g2d::Palettes streakColors; // member 14
};
[[nodiscard]] rom::Result<TradePathArt> readTradePathArt(const fs::Tree &tree);

// Phase 1's frames of the screen with the ball (trade.md, Phase 1's backdrop): engine A on the bottom screen until kPathSwap,
// on the top from it.
inline constexpr std::uint32_t kPathFirst = 539, kPathSwap = 759, kPathEnd = 1158;

// What frame `frame` of phase 1 shows: the map's zoom (4096ths: 4096 is 1:1) and its first row, and the light's
// colours 0-47 lit by the waves, or none once the light is on the other screen.
inline constexpr std::size_t kWaveColors = 48;
// A streak's pair: its upper half's centre on the top screen (the lower half 56 px under it).
struct TradeStreak {
	std::int32_t x = 0, y = 0;
};
struct TradePathView {
	std::uint32_t zoom = 0;
	std::int32_t mapY = 0;
	std::optional<std::array<bool, kWaveColors>> lit;
	std::vector<TradeStreak> streaks;
	bool finale = false;         // phase 5's map
	std::int32_t lightY = 0;     // the light's row at the screen's top
	std::int32_t centreY = 144;  // the zoom's centre on the screen
};
[[nodiscard]] TradePathView tradePathView(std::uint32_t frame);
// What frame `frame` of phase 5 shows (trade.md, Phase 5's backdrop): its map rising into view, the waves, the zoom.
[[nodiscard]] TradePathView tradeFinaleView(std::uint32_t frame);

// The phase's picture without the ball. `timeOfDay` 0-3 picks colours 16-47 of the map.
[[nodiscard]] render::Picture tradePathPicture(const TradePathArt &art, const TradePathView &view, std::uint8_t timeOfDay);

}  // namespace pt::apps
