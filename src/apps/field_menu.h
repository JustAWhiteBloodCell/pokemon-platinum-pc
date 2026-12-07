#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "apps/play.h"
#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "render/types.h"

// The field's menus as play draws them over the field (docs/design/field-menus.md): the YES/NO menu of command 62 and
// the signboard of commands 54-57. Pictures only; what they do is the scripts' (script::ScriptState).
namespace pt::apps {

// The menus' window: graphic/pl_winframe.narc member 0's nine frame tiles and member 24's colours, and the window's
// colours, graphic/pl_font.narc member 6's (field-menus.md, YES/NO menu).
struct MenuArt {
	formats::g2d::Tiles frame;
	std::array<std::uint16_t, 16> frameColors{}, windowColors{};
};
[[nodiscard]] rom::Result<MenuArt> readMenuArt(const fs::Tree &tree);

// Bank 361 of msgdata/pl_msg.narc, whose entries 41 and 42 are the YES/NO menu's words.
inline constexpr std::uint16_t kYesNoBank = 361, kYesEntry = 41, kNoEntry = 42;
// The cursor: a character code of the font, its right-pointing arrow.
inline constexpr std::uint16_t kMenuCursor = 0x11F;

// A window of `columns` x `rows` tiles in its frame, one tile wider all round: the picture's top left is the frame's.
// The window is filled with its colour 15 and the frame's colour 0 is clear.
[[nodiscard]] render::Picture menuWindow(const MenuArt &art, std::uint32_t columns, std::uint32_t rows);

// The YES/NO menu: its window 6 x 4 tiles at tile (25, 13), so its picture 64 x 48 at (192, 96); YES at the window's
// (8, 0), NO at (8, 16), the cursor at (0, 16 x cursor). `yes` and `no` are the entries' character codes.
inline constexpr std::array<std::int32_t, 2> kYesNoAt{192, 96};
[[nodiscard]] render::Picture yesNoPicture(const MenuArt &art, const formats::Font &font,
										   const std::vector<std::uint16_t> &yes, const std::vector<std::uint16_t> &no,
										   std::uint8_t cursor);

// A signboard's art, graphic/field_board.narc: member 0's frame tiles and member 1's colours, 16 a style.
struct BoardArt {
	formats::g2d::Tiles frame;
	std::vector<std::uint16_t> colors;
};
[[nodiscard]] rom::Result<BoardArt> readBoardArt(const fs::Tree &tree);
// The picture beside the text, for styles 0 and 1 only: member picture + 33 (style 0) or picture + 2 (style 1), 6 x 4
// tiles.
[[nodiscard]] rom::Result<formats::g2d::Tiles> readBoardPicture(const fs::Tree &tree, std::uint8_t style,
																std::uint16_t picture);

// The board in the message box's place, the screen's tile rows 18-23 (256 x 48 at (0, 144)): its frame around the text
// window, which is 20 x 4 tiles at tile (9, 19) beside the picture for styles 0 and 1, else 27 x 4 at (2, 19), filled
// with the style's colour 15. `text` is messagePicture's for the message, drawn in `textArt`; its letters are moved
// into the board's window and drawn in the style's colours 1 and 2.
[[nodiscard]] render::Picture boardPicture(const BoardArt &art, const formats::g2d::Tiles *picture, std::uint8_t style,
										   const render::Picture &text, const MessageArt &textArt);

}  // namespace pt::apps
