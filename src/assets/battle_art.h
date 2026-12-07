#pragma once

#include <cstdint>

#include "formats/g2d.h"
#include "formats/model_texture.h"
#include "fs/tree.h"
#include "rom/rom.h"

// What a battle is drawn from, read from the player's ROM (docs/design/battle-view.md): the background behind both
// sides and the Pokémon's sprites.
namespace pt::assets {

// The DS's main screen.
inline constexpr std::uint32_t kBattleWidth = 256, kBattleHeight = 192;

// The background, battle/graphic/pl_batt_bg.narc: tiles member `background` + 3, the screen member 2 for every
// background, colours member 0xAC + 3 x `background` + `timeIndex` (play.md's battle-view, `confirmed` for background 0
// by day). The screen's top left 256 x 192, colour index 0 as the palette's colour 0 (the backdrop). The platforms
// under the Pokémon are not in it (O41).
inline constexpr std::uint16_t kBattleBackgrounds = 0xAC - 3;  // the tiles members before the first palette
[[nodiscard]] rom::Result<formats::Image> battleBackground(const fs::Tree &tree, std::uint16_t background,
														   std::uint8_t timeIndex = 0);

// Which of a species' sprites: the player's from behind, the other side's from the front.
struct SpriteChoice {
	std::uint16_t species = 0;
	bool back = false;
	bool female = false;
	bool shiny = false;
};

// A Pokémon's still battle sprite, poketool/pokegra/pl_pokegra.narc: image member species x 6 + (back ? 0 : 2) +
// (female ? 0 : 1), colours species x 6 + 4 (+ 1 shiny); the left 80 x 80 of the 160 x 80 sheet, colour 0 clear.
// `height` is the blank rows below it, from poketool/pokegra/height.narc (member species x 4 + the same four
// choices), and `rise` the species' signed byte of poketool/pokegra/poke_yofs.narc; the game draws the sprite
// `height` - `rise` rows lower (battle-view.md). Species drawn from other archives (forms) and Spinda (spots) are
// refused (O41).
struct PokemonSprite {
	formats::Image picture;
	std::uint8_t height = 0;
	std::int8_t rise = 0;
};
inline constexpr std::uint32_t kSpriteSize = 80;
inline constexpr std::size_t kSpritesNotDrawn = 13;  // species refused, of 493
[[nodiscard]] rom::Result<PokemonSprite> pokemonSprite(const fs::Tree &tree, const SpriteChoice &choice);

}  // namespace pt::assets
