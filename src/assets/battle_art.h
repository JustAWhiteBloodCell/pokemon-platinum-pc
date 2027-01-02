#pragma once

#include <array>
#include <cstdint>
#include <vector>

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
// background, colours member 0xAC + 3 x `background` + `timeIndex` (battle-view.md,
// Background). The screen's top 192 rows at its full width, colour index 0 as the palette's colour 0 (the backdrop); a
// battle rests on its left 256 columns and opens further right. The platforms under the Pokémon are not in it.
inline constexpr std::uint16_t kBattleBackgrounds = 0xAC - 3;  // the tiles members before the first palette
[[nodiscard]] rom::Result<formats::Image> battleBackground(const fs::Tree &tree, std::uint16_t background,
														   std::uint8_t timeIndex = 0);

// A move's own background, of the same archive's members: its screen whole, whatever its size, colour index 0 clear. The
// screen's entries name the palette row the game puts the colours in; the member holds that row alone.
[[nodiscard]] rom::Result<formats::Image> moveBackground(const fs::Tree &tree, std::uint16_t tiles, std::uint16_t screen,
														 std::uint16_t colours);

// A move's flat pictures, members of wazaeffect/effectclact's four archives: each cell in a square with its (0, 0) at the
// middle, and the sequences that show them.
struct MoveCells {
	std::vector<formats::Image> cells;
	formats::g2d::Animations animations;
};
[[nodiscard]] rom::Result<MoveCells> moveCells(const fs::Tree &tree, std::uint16_t tiles, std::uint16_t colours, std::uint16_t cells,
											   std::uint16_t sequences);

// The platforms under the Pokémon, two sprites from battle/graphic/pl_batt_obj.narc picked by the battle's platform
// kind (0-23) and side (0 the player's, 1 the other side's) through tables in overlay 16 (battle-view.md): tiles from
// the side's table, its cells member 0x80 (side 0) or 0x83 (side 1), cell 0, colours three a kind (day, evening,
// night).
inline constexpr std::uint32_t kBattleOverlay = 16;
inline constexpr std::array<rom::CodeTable, 2> kPlatformTiles{{{kBattleOverlay, 0x34F5C}, {kBattleOverlay, 0x34F2C}}};
inline constexpr rom::CodeTable kPlatformColors{kBattleOverlay, 0x34FF4};
inline constexpr std::size_t kPlatformKinds = 24;
struct PlatformTables {
	std::array<std::array<std::uint16_t, kPlatformKinds>, 2> tiles{};
	std::array<std::array<std::uint16_t, 3>, kPlatformKinds> colors{};
};
// From bytes of overlay 16 that start at offset `start` in it.
[[nodiscard]] rom::Result<PlatformTables> readPlatformTables(rom::Bytes overlay, std::uint32_t start);
[[nodiscard]] rom::Result<PlatformTables> readPlatformTables(const rom::Image &image);
// The platform's cell drawn on a 256 x 256 picture, the cell's origin at its middle.
inline constexpr std::uint32_t kPlatformHalf = 128;
[[nodiscard]] rom::Result<formats::Image> battlePlatform(const fs::Tree &tree, const PlatformTables &tables,
														  std::uint8_t kind, std::uint8_t side, std::uint8_t timeIndex = 0);

// Which of a species' sprites: the player's from behind, the other side's from the front.
struct SpriteChoice {
	std::uint16_t species = 0;
	bool back = false;
	bool female = false;
	bool shiny = false;
	std::uint8_t form = 0;
	std::uint32_t personality = 0;  // for Spinda's spots; from the front only
	bool operator==(const SpriteChoice &) const = default;
};

// A Pokémon's still battle sprite, poketool/pokegra/pl_pokegra.narc: image member species x 6 + (back ? 0 : 2) +
// (female ? 0 : 1), colours species x 6 + 4 (+ 1 shiny); the left 80 x 80 of the 160 x 80 sheet, colour 0 clear.
// `height` is the blank rows below it, from poketool/pokegra/height.narc (member species x 4 + the same four
// choices), and `rise` the species' signed byte of poketool/poke_edit/pl_poke_data.narc; the game draws the sprite
// `height` - `rise` rows lower (battle-view.md). The species with pictures by form come from pl_otherpoke.narc
// (battle-view.md, Forms), a form past the species' last as form 0. A species of one gender shows it whatever is asked.
// Spinda is drawn without its spots (O41).
struct PokemonSprite {
	formats::Image picture;
	std::uint8_t height = 0;
	std::int8_t rise = 0;
	// The shadow under a front sprite, 64 x 16 (battle-view.md, Shadow), and how far right of the sprite's middle its
	// own is; empty from behind and for a species without one.
	formats::Image shadow{};
	std::int8_t shadowShift = 0;
};
inline constexpr std::uint32_t kSpriteSize = 80, kShadowWidth = 64, kShadowHeight = 16;
inline constexpr std::uint16_t kLastSpecies = 493;
[[nodiscard]] rom::Result<PokemonSprite> pokemonSprite(const fs::Tree &tree, const SpriteChoice &choice);

// Each species' delay before its cry as it comes in, in steps of 2 frames, seen from the front and from behind: two
// bytes of its record in pl_poke_data.narc (battle-view.md, The delay before a cry).
struct CryDelay {
	std::uint8_t front = 0, back = 0;
	// The frames from standing there to its animation's end, as a foe and on the player's side (battle-view.md, The
	// animation as one comes in).
	std::uint16_t moves = 0, backMoves = 0;
};
// `records` is the archive's one member; it must have every species.
[[nodiscard]] rom::Result<std::vector<CryDelay>> cryDelays(std::span<const std::uint8_t> records);
[[nodiscard]] rom::Result<std::vector<CryDelay>> readCryDelays(const fs::Tree &tree);
// The forms pl_otherpoke.narc has pictures of for `species`; 1 for a species of pl_pokegra.narc.
[[nodiscard]] std::uint8_t spriteForms(std::uint16_t species);
// The sprite for a scene the player is in: one that cannot be read is clear, with the reason on stderr, so the scene
// still plays to its end.
[[nodiscard]] PokemonSprite spriteOrClear(const fs::Tree &tree, const SpriteChoice &choice);

// A substitute's doll from behind and from the front (battle-view.md, A substitute's doll), each without a shadow; empty,
// with the reason on stderr, if it can't be read.
[[nodiscard]] std::array<PokemonSprite, 2> dollSprites(const fs::Tree &tree);

// The HP boxes' art (battle-view.md, HP boxes): each side's box, 128 tiles laid out as two 64 x 64 sprites side by
// side, from battle/graphic/pl_batt_obj.narc member 191 (side 0) or 188 (side 1), in colours member 71; the small
// digits of graphic/pl_font.narc member 4 (tiles 0-9, then '/'); and the strip of tiles in overlay 16 that the bars
// and the gender signs are copied from.
inline constexpr rom::CodeTable kHpStrip{kBattleOverlay, 0x3456C};
inline constexpr std::size_t kHpStripTiles = 0x4E;
inline constexpr std::size_t kHpBoxTiles = 128;
struct HpBoxArt {
	std::array<formats::g2d::Tiles, 2> boxes;
	// A double battle's, by battler: members 200, 194, 203 and 197 (battle-view.md, Double battles).
	std::array<formats::g2d::Tiles, 4> doubleBoxes;
	std::array<std::uint16_t, 16> colors{};
	formats::g2d::Tiles digits;
	formats::g2d::Tiles strip;
};
// The strip from bytes of overlay 16 that start at offset `start` in it.
[[nodiscard]] rom::Result<formats::g2d::Tiles> readHpStrip(rom::Bytes overlay, std::uint32_t start);
[[nodiscard]] rom::Result<HpBoxArt> readHpBoxArt(const rom::Image &image, const fs::Tree &tree);

}  // namespace pt::assets
