#pragma once

#include <array>
#include <cstdint>
#include <span>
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
// screen's window may be narrower (`columns`) or set the words further in (`wordsX`, from the window's left).
inline constexpr std::array<std::int32_t, 2> kYesNoAt{192, 96};
inline constexpr std::int64_t kYesNoWordsX = 8;
[[nodiscard]] render::Picture yesNoPicture(const MenuArt &art, const formats::Font &font,
										   const std::vector<std::uint16_t> &yes, const std::vector<std::uint16_t> &no,
										   std::uint8_t cursor, std::uint32_t columns = 6,
										   std::int64_t wordsX = kYesNoWordsX);

// A script's menu (field-menus.md, Script menus): the choice menu 64-67 or 72 shows, or 68-71's list. The window
// holds the options in `columns` columns filled down each column first, a row 16 pixels; the cursor stands before the
// option under it. `texts` are the options' letters. A list shows its rows from `top`, which the cursor moves only to
// keep itself in view (listTop).
inline constexpr std::size_t kListRows = 8;  // a list shows at most this many rows and scrolls
struct ScriptMenuLook {
	std::uint8_t columns = 1;
	std::size_t cursor = 0;
	bool list = false;
	std::size_t top = 0;
	std::uint32_t wide = 0;  // the window's width in tiles; 0 for the widest option's
	std::size_t rows = kListRows;  // a list's rows shown at once
};
// 742's list (script-commands/700-799.md, Commands 742, 748 and 749): 11 tiles wide, and it scrolls to keep the
// cursor `kTutorListMargin` rows from its top and bottom rows, but at the list's ends.
inline constexpr std::uint32_t kTutorListColumns = 11;
inline constexpr std::size_t kTutorListMargin = 3;
// A list's top row once the cursor is at `cursor` of `count` rows, from `top` before: the list scrolls only when the
// cursor comes within `margin` rows of its top or bottom row (68-71's lists: none).
[[nodiscard]] std::size_t listTop(std::size_t top, std::size_t cursor, std::size_t count, std::size_t margin = 0);
[[nodiscard]] render::Picture scriptMenuPicture(const MenuArt &art, const formats::Font &font,
												const std::vector<std::vector<std::uint16_t>> &texts, ScriptMenuLook look);
// Where the picture of a script's menu goes on the screen: its window at tile (x, y), or with `fromRight` ending at
// tile x, with `fromBottom` at tile y (Commands 826 and 827); the frame is a tile outside the window.
// 748's window of a tutor's move's costs (script-commands/700-799.md, Commands 742, 748 and 749): 10 x 16 tiles, its
// eight lines 16 pixels apart at the window's left, each shard's name (bank 361's entries 273 to 276) over its "x n"
// line (entry 277 with the cost in its buffer, three digits right-aligned). `bank` is bank 361.
inline constexpr std::uint16_t kTutorShardEntry = 273, kTutorCostEntry = 277;
inline constexpr std::size_t kTutorShards = 4, kTutorCostDigits = 3;
inline constexpr std::uint32_t kTutorCostsColumns = 10, kTutorCostsRows = 16;
[[nodiscard]] rom::Result<render::Picture> tutorCostsPicture(const MenuArt &art, const formats::Font &font,
															 std::span<const formats::Message> bank,
															 const std::array<std::uint8_t, kTutorShards> &costs);
[[nodiscard]] std::array<std::int32_t, 2> scriptMenuAt(std::uint8_t x, std::uint8_t y, bool fromRight, bool fromBottom,
													   render::Extent picture);

}  // namespace pt::apps
