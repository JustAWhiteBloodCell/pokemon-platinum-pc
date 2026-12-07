#pragma once

#include <array>
#include <cstdint>

#include "assets/battle_art.h"
#include "render/types.h"

// A battle drawn on one screen (docs/design/battle-view.md): the background with both Pokémon. Reads only; knows
// nothing of the battle's simulation.
namespace pt::apps {

// What the battle picture is made of: the background and the two sprites, 0 the player's (from behind), 1 the other
// side's (from the front).
struct BattleArt {
	formats::Image background;
	std::array<assets::PokemonSprite, 2> sprites;
};

// Where a sprite's 80 x 80 frame is drawn, its top left on the DS's screen before it is lowered by its height less its
// rise: the player's at (24, 73), the other side's at (152, 11) (battle-view.md, `likely`: measured on two battles).
// The player's sprite then bobs 0-2 rows lower in the game; it is drawn at the top of its bob (O41).
inline constexpr std::array<std::array<std::int32_t, 2>, 2> kSpriteAt{{{24, 73}, {152, 11}}};

// The background, then the other side's Pokémon, then the player's, each placed as kSpriteAt says.
render::Picture battlePicture(const BattleArt &art);

}  // namespace pt::apps
