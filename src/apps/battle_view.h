#pragma once

#include <array>
#include <cstdint>

#include "assets/battle_art.h"
#include "render/types.h"

// A battle drawn on one screen (docs/design/battle-view.md): the background with both Pokémon, and the message box.
// Reads only; knows nothing of the battle's simulation.
namespace pt::apps {

// What the battle picture is made of: the background, the two platforms and the two sprites, 0 the player's (from
// behind), 1 the other side's (from the front). A platform picture is assets::battlePlatform's, or empty for none.
// The message box is the field's (apps::messagePicture, style 0), or empty for none; where it is clear, the frame's
// colour 0, the battle draws `messageFill` (battle-view.md, Messages).
struct BattleArt {
	formats::Image background;
	std::array<formats::Image, 2> platforms;
	std::array<assets::PokemonSprite, 2> sprites;
	render::Picture message;
	std::uint16_t messageFill = 0;  // a 15-bit colour
};

// The frame colour the battle's message box shows where the field's is clear (battle-view.md, Messages).
inline constexpr std::uint8_t kMessageFrameFill = 10;
// Banks of msgdata/pl_msg.narc: the battle's messages, and the species' names, entry s for species s (battle-view.md,
// Messages).
inline constexpr std::uint16_t kBattleMessages = 368, kSpeciesNames = 412;
// The box's top left: the screen's tile rows 18-23, as in the field.
inline constexpr std::array<std::int32_t, 2> kMessageAt{0, 144};

// Where each platform's cell origin rests once the battle's opening slide is over: (64, 136) and (192, 88)
// (battle-view.md, `confirmed` on two battles; the slide itself is not drawn).
inline constexpr std::array<std::array<std::int32_t, 2>, 2> kPlatformAt{{{64, 136}, {192, 88}}};

// Where a sprite's 80 x 80 frame is drawn, its top left on the DS's screen before it is lowered by its height less its
// rise: the player's at (24, 73), the other side's at (152, 11) (battle-view.md, `likely`: measured on two battles).
// The player's sprite then bobs 0-2 rows lower in the game; it is drawn at the top of its bob (O41).
inline constexpr std::array<std::array<std::int32_t, 2>, 2> kSpriteAt{{{24, 73}, {152, 11}}};

// The background, the platforms, then the other side's Pokémon, then the player's, then the message box, each placed
// as above.
render::Picture battlePicture(const BattleArt &art);

}  // namespace pt::apps
