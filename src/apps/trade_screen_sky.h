#pragma once

#include <cstdint>

#include "formats/g2d.h"
#include "fs/tree.h"
#include "render/types.h"
#include "rom/rom.h"

// The trade demo's phases 2 to 4 (docs/re/trade.md, The sky and the crossing): the sky the ball leaves and arrives
// across, and the crossing between them.
namespace pt::apps {

struct TradeSkyArt {
	formats::g2d::Tiles skyTiles;        // member 16
	formats::g2d::Screen sky;            // member 15, 256 x 512
	formats::g2d::Palettes skyColors;    // member 17: one row of 16 colours a time of day
	formats::g2d::Tiles crossTiles;      // member 19
	formats::g2d::Screen crossing;       // member 18, 256 x 192
	formats::g2d::Palettes crossColors;  // member 20
};
[[nodiscard]] rom::Result<TradeSkyArt> readTradeSkyArt(const fs::Tree &tree);

// The sky as the screen with the ball shows it: its first 192 rows on the top screen, from row kSkyBottomRow on the
// bottom one.
inline constexpr unsigned kSkyBottomRow = 256;
[[nodiscard]] render::Picture tradeSkyPicture(const TradeSkyArt &art, bool onTop);
// Phase 3's backdrop.
[[nodiscard]] render::Picture tradeCrossingPicture(const TradeSkyArt &art);

// Phase 3's Pokémon (trade.md, The crossing's Pokémon): each picture's top row on the top screen at `frame`, as its
// layer's Y scroll puts it, from 0 to kCrossingWrap - 1 (a picture near the wrap shows from its top minus kCrossingWrap).
// The sent one's layer is drawn over the received one's, both over the backdrop.
inline constexpr std::int64_t kCrossingWrap = 512;
inline constexpr std::int64_t kSentX = 160, kReceivedX = 16;
struct CrossingTops {
	std::int64_t sent = 0, received = 0;
};
[[nodiscard]] CrossingTops tradeCrossingTops(std::uint32_t frame);

}  // namespace pt::apps
