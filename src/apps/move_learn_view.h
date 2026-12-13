#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "apps/menu_window.h"
#include "apps/move_learn_screen.h"
#include "formats/g2d.h"
#include "formats/move.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "render/types.h"
#include "rom/rom.h"

// The move-learning screen's picture (docs/design/field-menus.md, The move-learning screen).
namespace pt::apps {

// A sprite's parts: its tiles, cells and animations.
struct LearnSprite {
	formats::g2d::Tiles tiles;
	formats::g2d::Cells cells;
	formats::g2d::Animations animations;
};

// An icon of pl_batt_obj.narc: its tiles and its colour row there.
struct LearnIcon {
	formats::g2d::Tiles tiles;
	std::uint8_t row = 0;
};

// waza_oshie_gra.narc's layer and sprites, pl_batt_obj.narc's type, contest kind and category icons, and the texts:
// bank 645's labels, bank 646's descriptions and bank 647's names by move, bank 210's contest descriptions.
struct MoveLearnArt {
	formats::g2d::Tiles backTiles;
	formats::g2d::Screen back;
	formats::g2d::Palettes backColors;
	LearnSprite cursor, pageArrows, scrollArrows;
	formats::g2d::Palettes spriteColors;  // the screen's rows, then pl_batt_obj's icon rows
	formats::g2d::Cells iconCells;
	std::vector<LearnIcon> typeIcons;      // types 0-17, then the five contest kinds
	std::array<LearnIcon, 3> kindIcons;    // physical, special, status
	std::vector<formats::Message> labels;  // bank 645
	std::vector<formats::Message> descriptions, names, contestDescriptions;
	std::vector<std::int8_t> appeals;  // by contest effect, from ARM9's table
};
// `glyphs`: the font's, for reading the banks.
[[nodiscard]] rom::Result<MoveLearnArt> readMoveLearnArt(const rom::Image &image, const fs::Tree &tree,
													 std::size_t glyphs);

// What the picture is drawn with besides the art: the fonts, the message box's frame, the YES/NO window and its words,
// and the move records by id.
struct MoveLearnLook {
	const MoveLearnArt *art = nullptr;
	const formats::Font *font = nullptr;     // the windows' (font 0)
	const formats::Font *message = nullptr;  // the message box's (font 1)
	const MessageArt *text = nullptr;
	const MenuArt *menu = nullptr;
	std::vector<std::uint16_t> yes, no;
	const std::vector<formats::move::Move> *moves = nullptr;
};
[[nodiscard]] render::Picture moveLearnPicture(const MoveLearnLook &look, const MoveLearnScreen &screen);

}  // namespace pt::apps
