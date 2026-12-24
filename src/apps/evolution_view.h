#pragma once

#include <cstdint>
#include <vector>

#include "apps/evolution_screen.h"
#include "apps/menu_window.h"
#include "assets/battle_art.h"
#include "formats/g2d.h"
#include "fs/tree.h"
#include "render/types.h"

// The evolution scene's picture (docs/design/evolution.md).
namespace pt::apps {

// The backdrop, which the hatch scene shares, and the texts' art.
struct EvolutionArt {
	formats::g2d::Tiles backTiles;
	formats::g2d::Screen backScreen;
	formats::g2d::Palettes backColors;
	formats::Font font;
	MenuArt menu;
	std::vector<std::uint16_t> yes, no;
};
[[nodiscard]] rom::Result<EvolutionArt> readEvolutionArt(const fs::Tree &tree);

struct EvolutionLook {
	const EvolutionArt *art = nullptr;
	const MessageArt *box = nullptr;  // the message box in the player's frame
	const assets::PokemonSprite *from = nullptr, *to = nullptr;  // none for a species whose sprite is not drawn
};
// The upper screen, 256 x 192, opaque.
[[nodiscard]] render::Picture evolutionPicture(const EvolutionLook &look, const EvolutionScreen &screen);

}  // namespace pt::apps
