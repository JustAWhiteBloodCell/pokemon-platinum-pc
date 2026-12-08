#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "render/types.h"
#include "rom/rom.h"

// A menu's window and the YES/NO menu, which the field menu and other screens share (docs/design/field-menus.md).
namespace pt::apps {

// A menu's window: graphic/pl_winframe.narc member 0's nine frame tiles and member 24's colours, and the window's
// colours, graphic/pl_font.narc member 6's (field-menus.md, YES/NO menu).
struct MenuArt {
	formats::g2d::Tiles frame;
	std::array<std::uint16_t, 16> frameColors{}, windowColors{};
};
// Plain: the YES/NO menu's. List: the field menu's, member 1's tiles and pl_font.narc member 7's window colours, with
// the same frame colours (field-menus.md, Field menu).
enum class MenuStyle : std::uint8_t { Plain, List };
[[nodiscard]] rom::Result<MenuArt> readMenuArt(const fs::Tree &tree, MenuStyle style = MenuStyle::Plain);

// Bank 361 of msgdata/pl_msg.narc, whose entries 41 and 42 are the YES/NO menu's words.
inline constexpr std::uint16_t kYesNoBank = 361, kYesEntry = 41, kNoEntry = 42;
// The cursor: a character code of the font, its right-pointing arrow.
inline constexpr std::uint16_t kMenuCursor = 0x11F;

// A window of `columns` x `rows` tiles in its frame, one tile wider all round: the picture's top left is the frame's.
// The window is filled with its colour 15 and the frame's colour 0 is clear.
[[nodiscard]] render::Picture menuWindow(const MenuArt &art, std::uint32_t columns, std::uint32_t rows);

// The YES/NO menu: its window 6 x 4 tiles at tile (25, 13), so its picture 64 x 48 at (192, 96); YES at the window's
// (8, 0), NO at (8, 16), the cursor at (0, 16 x cursor). `yes` and `no` are the entries' character codes. Another
// screen's window may be narrower (`columns`).
inline constexpr std::array<std::int32_t, 2> kYesNoAt{192, 96};
[[nodiscard]] render::Picture yesNoPicture(const MenuArt &art, const formats::Font &font,
										   const std::vector<std::uint16_t> &yes, const std::vector<std::uint16_t> &no,
										   std::uint8_t cursor, std::uint32_t columns = 6);

}  // namespace pt::apps
