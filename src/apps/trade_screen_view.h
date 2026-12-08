#pragma once

#include <string>
#include <utility>

#include "apps/trade_screen.h"
#include "apps/trade_screen_path.h"
#include "apps/trade_screen_sky.h"
#include "assets/battle_art.h"
#include "formats/g2d.h"
#include "fs/tree.h"
#include "render/types.h"

// The trade demo's picture (docs/design/trade.md): the screen that shows the ball, the Pokémon and the messages.
namespace pt::apps {

inline constexpr const char *kTradeArchive = "graphic/demo_trade.narc";

// Member `n` of the archive, read by `reader` (a formats::g2d reader); an error names the member.
template <typename T, typename Reader>
rom::Result<T> readTradeMember(const fs::Tree &tree, std::size_t n, Reader reader) {
	auto bytes = tree.member(kTradeArchive, n);
	if (!bytes) {
		return std::unexpected(formats::g2d::Error{std::string(kTradeArchive) + ": " + bytes.error().message});
	}
	auto got = reader(*bytes);
	if (!got) {
		return std::unexpected(formats::g2d::Error{std::string(kTradeArchive) + " member " + std::to_string(n) + ": " +
												   got.error().message});
	}
	return std::move(*got);
}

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
	TradeSkyArt sky;       // phases 2 to 4
};

[[nodiscard]] rom::Result<TradeArt> readTradeArt(const fs::Tree &tree);

// The screen that shows the ball, the Pokémon and the messages, 256 x 192: phases 0 and 6 (the stage, the Pokémon's
// front sprite and `message`, the message box picture or none), phase 1's backdrop, the sky and the crossing of phases
// 2 to 4 with the flashes of 2 and 4 and the two Pokémon of 3, and phase 5's map, waves and zoom.
[[nodiscard]] render::Picture tradePicture(const TradeArt &art, const TradeScreen &screen,
                                           const assets::PokemonSprite &given, const assets::PokemonSprite &received,
                                           const render::Picture *message);

}  // namespace pt::apps
