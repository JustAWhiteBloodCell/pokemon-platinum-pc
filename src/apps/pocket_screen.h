#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"
#include "sim/bag.h"

// The bag's screen of the field menu (docs/design/pocket-screen.md): its list of a pocket's items, the pockets, and the
// cursor the game keeps for each pocket while it runs.
namespace pt::apps {

inline constexpr std::uint8_t kPocketCount = 8;
// The list shows 9 rows; the cursor keeps 3 rows of the list above it and below it while there are more.
inline constexpr std::uint8_t kPocketRowsShown = 9, kPocketMargin = 3;

// The screen's sounds (pocket-screen.md, Sounds): a cursor move plays the next of three in turn; a pocket change; a
// choice, or going back.
inline constexpr std::array<std::uint16_t, 3> kPocketCursorSounds{0x6CC, 0x6CD, 0x6CE};
inline constexpr std::uint16_t kPocketSound = 0x6CA, kPocketChoiceSound = 0x5DC;

// Where a pocket's cursor is: the first list index shown, and the cursor's row among those shown.
struct PocketPlace {
	std::uint8_t scroll = 0, row = 1;
	bool operator==(const PocketPlace &) const = default;
};
// What the game keeps between openings while it runs, not in the save: each pocket's place and the pocket shown.
struct PocketMemory {
	std::array<PocketPlace, kPocketCount> places{};
	std::uint8_t pocket = 0;
	bool operator==(const PocketMemory &) const = default;
};

// A pocket's list: a blank row, the pocket's items, CLOSE BAG and a blank row. Its length, from the item count.
[[nodiscard]] constexpr std::uint16_t pocketListLength(std::size_t items) { return static_cast<std::uint16_t>(items + 3); }

// The screen while it is open.
struct PocketScreen {
	PocketMemory at;
	std::uint8_t turn = 0;  // the next cursor sound
	std::vector<std::uint16_t> sounds;  // asked for by the last step
	bool closed = false;
	// Script command 376's bag (pocket-screen.md, Picking for a script): only `at.pocket` shows, its icon alone at
	// kOnePocketIconX, with no arrows, and the pocket does not change.
	bool onePocket = false;
};
inline constexpr std::int64_t kOnePocketIconX = 46;

// Opens the screen where `memory` left it, each place fitted to the pocket's list now.
[[nodiscard]] PocketScreen openPocketScreen(const PocketMemory &memory, const sim::bag::Bag &bag);

// The list index the cursor is on: 1 to the item count for an item, the count + 1 for CLOSE BAG.
[[nodiscard]] constexpr std::uint16_t pocketIndex(const PocketPlace &place) { return place.scroll + place.row; }

// One frame of the open screen: Up and Down move the cursor within the list's items and CLOSE BAG, scrolling the list
// to keep its margin; Left and Right change the pocket, round from one end to the other; Cancel, or Confirm on CLOSE
// BAG, closes it. Returns the item Confirm chose.
[[nodiscard]] std::optional<std::uint16_t> stepPocketScreen(PocketScreen &screen, const sim::bag::Bag &bag,
															const input::Actions &pressed);
// The mouse on it (controls.md, Party, bag, Pokédex, boxes, the trainer card): a click on a row of the list walks the
// cursor there by the screen's own steps, its scrolling included, or on the cursor's row presses Confirm; a click on a
// pocket's icon walks to that pocket, one on an arrow presses Left or Right. Returns the presses left for the step.
[[nodiscard]] input::Actions pointedPocket(PocketScreen &screen, const sim::bag::Bag &bag, input::Actions pressed,
										   const input::Pointer &pointer);

// The screen's art (pocket-screen.md, The picture): graphic/pl_bag_gra.narc member 11's tiles in member 12's colours,
// with member 22's 16 as row 13; member 13's screen (BG layer 3) and member 14's (BG layer 1). The words: pl_font.narc
// member 0, bank 7's count sign (38), CLOSE BAG (41) and its description (94), the pockets' names (bank 395), the items' names (392) and
// descriptions (391).
struct PocketArt {
	formats::g2d::Tiles tiles;
	std::vector<std::uint16_t> colors;
	formats::g2d::Screen back, front;
	formats::Font font;
	std::vector<std::uint16_t> times, close;
	formats::Message closeText;  // CLOSE BAG's description
	std::vector<formats::Message> pockets, names, descriptions;
	// The sprites (pocket-screen.md, Sprites): the bag (cells 1, tiles 2, colours 3; a girl's 5, 6 and 7), the arrows
	// (9 and 10), the pocket's mark (24 and 25) and the cursor's bar (27 and 28), these three in member 20's colours.
	struct Sprite {
		formats::g2d::Cells cells;
		formats::g2d::Tiles tiles;
	};
	std::array<Sprite, 2> bags;
	std::array<formats::g2d::Palettes, 2> bagColors;
	Sprite arrows, mark, bar;
	formats::g2d::Palettes spriteColors;
	// The pockets' icons: member 21, a sheet 32 tiles wide, pocket k's icon (10 x 10) at x 32k, its chosen look 16 on.
	formats::g2d::Tiles icons;
	// The items' icons: itemtool/itemdata/item_icon.narc member 1's cells; by item, the members of its tiles and colours
	// in the ARM9 table kItemIconTable (8 bytes an item: +2 tiles, +4 colours), and 709 and 710 for CLOSE BAG.
	formats::g2d::Cells itemCells;
	std::vector<std::array<std::uint16_t, 2>> itemIcons;
	// The berries' numbers (pocket-screen.md, The list): graphic/pl_font.narc member 4's tiles, digits 0-9 at tiles
	// 0-9 and the "No." mark at tiles 13 and 14.
	formats::g2d::Tiles numbers;
};
inline constexpr std::array<std::uint16_t, 2> kCloseIcon{709, 710};
// A berry's number is its item less kBerryNumberBase (Cheri, 149, is No.01), two digits: the mark at a row's x 0,
// the digits from kBerryDigitsX, the name kBerryNameShift on; all kBerryNumberDrop below the row's text.
inline constexpr std::uint16_t kBerryNumberBase = 148;
inline constexpr std::size_t kNumberMark = 13;
inline constexpr std::int64_t kBerryDigitsX = 16, kBerryNameShift = 35, kBerryNumberDrop = 5;
void drawBerryNumber(render::Picture &out, const PocketArt &art, unsigned number, std::int64_t x, std::int64_t y,
					 std::uint16_t ink, std::uint16_t shadow);
// An item's icon: its tiles and colours.
struct ItemIcon {
	formats::g2d::Tiles tiles;
	formats::g2d::Palettes colors;
};
// The icon of `item`, or CLOSE BAG's for none.
[[nodiscard]] rom::Result<ItemIcon> readItemIcon(const fs::Tree &tree, const PocketArt &art, std::optional<std::uint16_t> item);
inline constexpr std::uint16_t kBagBank = 7, kTimesEntry = 38, kCloseEntry = 41, kCloseTextEntry = 94, kPocketNameBank = 395, kItemNameBank = 392,
							   kItemTextBank = 391;
[[nodiscard]] rom::Result<PocketArt> readPocketArt(const fs::Tree &tree);

// The screen's picture, 256 x 192, opaque, without its sprites: layer 3; the list's rows in the window of 17 x 18
// tiles at tile (14, 0), 16 pixels a row from the window's top: each item's name at the window's x 0 and its count,
// the sign at 109 and up to three digits that end at 134, and CLOSE BAG, in colours 1 and 2 of row 3; layer 1 over
// them; the pockets' icons at (7 + 11k, 91) in colour row 13, the pocket shown in its chosen look; the pocket's name
// centred on x 50 at y 106, in colours 1 and 2 of row 3; the cursor's item's description, or CLOSE
// BAG's, from (40, 144), lines 16 apart, in white with a black shadow. Over them the sprites, by their centres: the bag at (48, 50) in
// the pocket's cell, the cursor's bar at (177, 16 x row + 8), the arrows at (1, 96) and (99, 96), and the pocket's mark
// at (13 + 11 x pocket, 97); `icon`, the cursor's item's or CLOSE BAG's, at (22, 172). `female` picks the girl's bag.
// While an item is `chosen` (its menu or a message open) the description is not drawn, the item menu's box taking its
// place, and the bar and the mark take the row of member 20's colours after the one their cells name (the game's OAM
// shows rows 1 and 2).
inline constexpr std::array<std::uint8_t, kPocketCount> kBagCells{1, 3, 4, 7, 2, 6, 5, 0};
[[nodiscard]] render::Picture pocketPicture(const PocketArt &art, const sim::bag::Bag &bag, const PocketScreen &screen,
											const ItemIcon *icon = nullptr, bool female = false, bool chosen = false);
// The item whose icon the screen shows: the cursor's, or none on CLOSE BAG.
[[nodiscard]] std::optional<std::uint16_t> shownItem(const sim::bag::Bag &bag, const PocketScreen &screen);

}  // namespace pt::apps
