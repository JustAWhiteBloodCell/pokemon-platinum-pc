#pragma once

// Command 299's autograph screen's art and pictures (docs/design/field-menus.md, The autograph screen): its bottom
// screen, where the autograph is drawn, from graphic/mysign.narc and bank 425 of the player's ROM.

#include <array>
#include <cstdint>
#include <vector>

#include "apps/autograph_screen.h"
#include "apps/menu_draw.h"
#include "apps/play.h"
#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "render/types.h"
#include "rom/rom.h"

namespace pt::apps {

struct AutographArt {
	formats::g2d::Screen backdrop;    // member 5, the bottom screen's BG2
	formats::g2d::Tiles backdropTiles;  // member 3
	std::vector<std::uint16_t> colors;  // member 0: the bottom screen's background rows 0 to 2
	formats::g2d::Cells cells;          // members 8 (cells), 7 (tiles), 9 (animations) and 1 (colours): DONE
	formats::g2d::Tiles spriteTiles;
	formats::g2d::Animations animations;
	formats::g2d::Palettes spriteColors;
	formats::Font font;
	MessageArt box;  // the message box's frame in the options' style, and the standard font's row
	std::vector<formats::Message> lines;  // bank 425
	// graphic/touch_subwindow.narc: the YES/NO box's tiles (member 1), its two rows of colours (member 0: YES's,
	// then NO's) and each button's four frames (members 2, 4, 6, 8 for YES and 3, 5, 7, 9 for NO).
	formats::g2d::Tiles answerTiles;
	std::vector<std::uint16_t> answerColors;
	std::array<std::array<formats::g2d::Screen, 4>, 2> answers;
};
[[nodiscard]] rom::Result<AutographArt> readAutographArt(const fs::Tree &tree, std::uint8_t frameStyle = 0);

// Entries 10 and 11's letters as their window prints them (AutographScreen::letters).
[[nodiscard]] std::array<std::uint32_t, 2> autographLetters(const AutographArt &art);

// The bottom screen as the game shows it in `screen`'s state, and the PC's pen over it.
[[nodiscard]] render::Picture autographBottom(const AutographArt &art, const AutographScreen &screen);
// The PC's pen over it while drawing: ours, a cross 7 pixels wide in the canvas's ink, ringed in its paper, at the
// point the pen touches.
void drawAutographPen(render::Picture &out, const AutographArt &art, const AutographScreen &screen);

}  // namespace pt::apps
