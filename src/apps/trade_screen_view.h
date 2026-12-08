#pragma once

#include "apps/trade_screen.h"
#include "apps/trade_screen_path.h"
#include "assets/battle_art.h"
#include "formats/g2d.h"
#include "fs/tree.h"
#include "render/types.h"

// The trade demo's picture (docs/design/trade.md): the screen that shows the ball, the Pokémon and the messages.
namespace pt::apps {

inline constexpr const char *kTradeArchive = "graphic/demo_trade.narc";

// A layer's tiles, screen and colours.
struct TradeLayer {
	formats::g2d::Tiles tiles;
	formats::g2d::Screen screen;
	formats::g2d::Palettes colors;
};

// A set of sprites: cells, their animations, tiles and colours.
struct TradeSprites {
	formats::g2d::Cells cells;
	formats::g2d::Animations animations;
	formats::g2d::Tiles tiles;
	formats::g2d::Palettes colors;
};

struct TradeArt {
	TradeLayer stage;      // the backdrop of phases 0 and 6
	TradeSprites objects;  // the platform and the ball's sprites
	TradePathArt path;     // phase 1's
};

[[nodiscard]] rom::Result<TradeArt> readTradeArt(const fs::Tree &tree);

// The screen that shows the ball, the Pokémon and the messages, 256 x 192: phases 0 and 6 (the stage, the Pokémon's
// front sprite and `message`, the message box picture or none), phase 1's backdrop, black in the others.
[[nodiscard]] render::Picture tradePicture(const TradeArt &art, const TradeScreen &screen,
                                           const assets::PokemonSprite &given, const assets::PokemonSprite &received,
                                           const render::Picture *message);

}  // namespace pt::apps
