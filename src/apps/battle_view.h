#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "assets/battle_art.h"
#include "formats/text.h"
#include "render/types.h"

// A battle drawn on one screen (docs/design/battle-view.md): the background with both Pokémon, and the message box.
// Reads only; knows nothing of the battle's simulation.
namespace pt::apps {

// What the battle picture is made of: the background, the two platforms and the two sprites, 0 the player's (from
// behind), 1 the other side's (from the front). A platform picture is assets::battlePlatform's, or empty for none.
// The message box is the field's (apps::messagePicture, style 0), or empty for none; where it is clear, the frame's
// colour 0, the battle draws `messageFill` (battle-view.md, Messages).
// Where a battle's pictures stand while it opens (docs/design/battle-view.md, Opening); as made, the battle at rest.
inline constexpr std::uint8_t kMixParts = 16;     // parts of a mix of two colours
inline constexpr std::uint32_t kFullPokemonSize = 256;    // a Pokémon's own size
struct Tint {
	std::uint16_t color = 0;   // a 15-bit colour
	std::uint8_t amount = 0;   // of kMixParts: this much of it
};
struct PokemonShown {
	bool hidden = false;
	std::uint32_t size = kFullPokemonSize;  // of kFullPokemonSize, its feet staying where they are
	// Of that again, across and down, as a move's animation stretches it.
	std::uint32_t wide = kFullPokemonSize, high = kFullPokemonSize;
	Tint tint{};
	bool aboutMiddle = false;  // or its picture's middle, as it goes into a ball
	std::int32_t right = 0, down = 0;  // dots it is off its place, its shadow with it to the side alone
	// Clockwise, of a turn's 65536, about a point `turnAbout` right of its frame's middle and `turnLower` under it; its
	// shadow stays.
	std::int32_t turn = 0, turnAbout = 0, turnLower = 0;
	std::int32_t sunk = 0;	// dots it is in the ground: lower, and not seen below its feet's place
	std::optional<std::int32_t> risen{};  // or dots it is out of it, from none of it seen; in place once it is out
};
// A picture over the Pokémon and under the HP boxes: a trainer, a ball.
struct StagePicture {
	formats::Image picture;
	std::int32_t left = 0, top = 0;
	std::uint8_t opacity = kMixParts;
	Tint tint{};
};
// A double of a battler's Pokémon, over the Pokémon and the move's layer and under the HP boxes.
struct StageDouble {
	std::size_t battler = 0;
	std::int32_t right = 0, down = 0;		 // dots off its place
	std::uint32_t wide = kFullPokemonSize, high = kFullPokemonSize;	 // about its picture's middle
	std::uint8_t own = kMixParts, under = 0;  // of kMixParts: its own light and that under it, added
	std::uint16_t grey = 0;  // not in its colours: how bright a grey of 256, or 0
	bool fromFoot = false;	 // another size from its feet, not about its middle
	bool behind = false;	 // the Pokémon
	Tint tint{};
	std::span<const std::int8_t> rows{};  // dots to the right of each row of its frame, if any
};

// A move's water, over the ground and under the Pokémon.
struct StageWater {
	std::shared_ptr<const formats::Image> picture;	// none: no water
	std::array<std::int32_t, 2> at{};  // its dot at the screen's top left; it goes round to the sides alone
	std::uint8_t own = 0, under = kMixParts;
};

// A move's flat picture, over its layer and under the HP boxes.
struct StageFlat {
	std::shared_ptr<const formats::Image> picture;
	std::array<std::int32_t, 2> at{};  // its middle
	std::array<std::uint32_t, 2> size{256, 256};  // across and down, of 256, about its middle, as the turn is
	std::int32_t turn = 0;			   // of 65,536, clockwise
	bool mirrored = false;
	bool behind = false;  // the Pokémon
	std::uint8_t own = kMixParts, under = 0;  // of kMixParts: its light and that of what it lies over, added
};

// A picture seen only where a Pokémon is, over it, round at its edges.
struct StageCover {
	std::uint8_t battler = 0;
	std::shared_ptr<const formats::Image> picture;
	std::int32_t left = 0;	// its dot at the screen's left edge
	std::uint8_t own = 0, under = kMixParts;  // of kMixParts: its light and the Pokémon's, added
};

struct BattleStage {
	std::int32_t slide = 0;  // dots the platforms and the foe have to go: the foe's side to the right, the player's left
	std::int32_t drift = 0;  // dots the background is right of its place
	// And, besides, the background and the platforms, as an earthquake shakes them; no rows of it come in at an edge.
	std::int32_t ground = 0, groundDown = 0;
	std::uint8_t white = 0;  // how white the background and the platforms are
	std::uint8_t box = kMixParts;  // the message box's brightness, up from black
	// By battler, two in a single battle and four in a double one.
	std::array<PokemonShown, 4> pokemon{};
	std::array<std::optional<std::int32_t>, 4> hpBoxes{0, 0, 0, 0};  // dots each is outside its place; none: not there
	std::vector<StagePicture> pictures;
	std::vector<StageDouble> doubles;
	std::vector<StageFlat> flats;
	std::uint8_t flash = 0;	 // of kMixParts: how white all under the doubles and the flat pictures is
	std::optional<StageCover> cover{};	// with the doubles, over what the stage draws
	Tint backdrop{};  // over the background and the platforms, as a move's animation has it
	bool grey = false;	// those two without their colours
	bool noShadows = false;
	StageWater water{};
	std::int32_t shut = 0;	// dots from each side that are black before the backdrop's tint, under the Pokémon
	// A move's own background in the place of the battle's and its platforms, round at its edges; may be none.
	std::shared_ptr<const formats::Image> instead{};
	std::array<std::int32_t, 2> insteadAt{};  // its dot at the screen's top left
	std::array<std::int8_t, assets::kBattleHeight> insteadBent{};  // dots each row is taken further right from
	// Draws on a layer over the picture and under the HP boxes, where the Pokémon and their shadows are solid and all else is empty; may be none.
	std::function<void(formats::Image &)> over;
};

struct BattleArt {
	formats::Image background;
	std::array<formats::Image, 2> platforms;
	std::array<assets::PokemonSprite, 2> sprites;
	render::Picture message;
	std::uint16_t messageFill = 0;  // a 15-bit colour
	std::array<formats::Image, 2> hpBoxes;  // hpBoxPicture's, or empty for none
	BattleStage stage{};
	std::array<assets::PokemonSprite, 2> dolls{};  // a substitute's, from behind and from the front
};

// What an HP box shows of its Pokémon (battle-view.md, HP boxes). `female` is none for a genderless one; the EXP
// within the level is drawn on the player's box alone.
struct HpBoxShown {
	std::vector<std::uint16_t> name;  // character codes
	std::optional<bool> female;
	std::uint8_t level = 1;
	std::uint16_t hp = 0, maxHp = 0;
	std::uint32_t exp = 0, expToNext = 0;
};

// A bar's filled pixels: value x width / max, rounded down, but at least 1 while the value is above 0.
[[nodiscard]] std::uint32_t barFill(std::uint32_t value, std::uint32_t max, std::uint32_t width);
// Side 0's box (the player's) or side 1's, 128 x 64, colour 0 clear.
[[nodiscard]] formats::Image hpBoxPicture(const assets::HpBoxArt &art, const formats::Font &font, std::size_t side,
										  const HpBoxShown &shown);
// Where each box's top left is: the player's at (128, 85), the other side's at (-6, 8) (battle-view.md).
inline constexpr std::array<std::array<std::int32_t, 2>, 2> kHpBoxAt{{{128, 85}, {-6, 8}}};
// A double battle's box for battler 0-3 (0 and 2 the player's), 128 x 64: the player's show no HP numbers or EXP bar
// (battle-view.md, Double battles).
[[nodiscard]] formats::Image doubleHpBoxPicture(const assets::HpBoxArt &art, const formats::Font &font,
												std::size_t battler, const HpBoxShown &shown);
inline constexpr std::array<std::array<std::int32_t, 2>, 4> kDoubleHpBoxAt{{{128, 75}, {0, -12}, {134, 104}, {-6, 17}}};
// Where a double battle's sprite frames are drawn, as kSpriteAt, by battler.
inline constexpr std::array<std::array<std::int32_t, 2>, 4> kDoubleSpriteAt{{{0, 73}, {176, 11}, {40, 81}, {136, 3}}};

// The frame colour the battle's message box shows where the field's is clear (battle-view.md, Messages).
inline constexpr std::uint8_t kMessageFrameFill = 10;
// Banks of msgdata/pl_msg.narc: the battle's messages, and the species' names, entry s for species s (battle-view.md,
// Messages).
inline constexpr std::uint16_t kBattleMessages = 368, kSpeciesNames = 412;
// The box's top left: the screen's tile rows 18-23, as in the field.
inline constexpr std::array<std::int32_t, 2> kMessageAt{0, 144};

// Where each platform's cell origin rests once the battle's opening slide is over: (64, 136) and (192, 88)
// (battle-view.md, Opening).
inline constexpr std::array<std::array<std::int32_t, 2>, 2> kPlatformAt{{{64, 136}, {192, 88}}};

// Where a sprite's 80 x 80 frame is drawn, its top left on the DS's screen before it is lowered by its height less its
// rise: the player's at (24, 73), the other side's at (152, 11) (battle-view.md, Placement).
// The player's sprite then bobs 0-2 rows lower in the game; it is drawn at the top of its bob (O41).
inline constexpr std::array<std::array<std::int32_t, 2>, 2> kSpriteAt{{{24, 73}, {152, 11}}};
// The middles a move's flat pictures go by (move-pictures.md, Flat pictures).
[[nodiscard]] std::array<std::array<std::int32_t, 2>, 4> flatMiddles(bool doubles);

// The background, the platforms, the other side's shadow and Pokémon, then the player's Pokémon, the stage's pictures,
// the HP boxes, then the message box, each placed as above and as the stage has it.
render::Picture battlePicture(const BattleArt &art);

// A double battle's picture: as BattleArt, with four sprites and four boxes by battler.
struct DoubleArt {
	formats::Image background;
	std::array<formats::Image, 2> platforms;
	std::array<assets::PokemonSprite, 4> sprites;
	render::Picture message;
	std::uint16_t messageFill = 0;
	std::array<formats::Image, 4> hpBoxes;
	BattleStage stage{};
	std::array<assets::PokemonSprite, 2> dolls{};
};
// As battlePicture: the sprites and then the boxes in battler order 3, 1, 0, 2, so 1 over 3 and 2 over 0.
render::Picture doubleBattlePicture(const DoubleArt &art);

}  // namespace pt::apps
