// The field bag's item menu: what Confirm on an item opens (pocket-screen.md, The item menu).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "formats/item.h"
#include "formats/save.h"
#include "fs/tree.h"
#include "apps/menu_window.h"
#include "apps/play.h"
#include "input/controls.h"
#include "render/types.h"

namespace pt::apps {

// The menu's entries, in the order the game lists them.
enum class ItemChoice : std::uint8_t { CheckTag, Use, Check, Open, Walk, Give, Trash, Register, Deselect, Cancel };

// Bits of an item record's word at 8 (items.md): no GIVE or TRASH; REGISTER offered.
inline constexpr std::uint16_t kItemNoGive = 1u << 5, kItemRegistrable = 1u << 6;
inline constexpr std::uint16_t kPoffinCase = 449, kBicycle = 450;  // their uses are called OPEN, and WALK when riding

// The entries for `item` in `pocket`: CHECK TAG in Berries; a use entry when the item has a field use (CHECK for Mail,
// OPEN for the Poffin Case, WALK for the Bicycle while `riding`, USE otherwise); GIVE and, outside TMs & HMs, TRASH unless the record says no; REGISTER when
// the record allows it, or DESELECT when `item` is `registered`; CANCEL.
[[nodiscard]] std::vector<ItemChoice> itemChoices(const formats::item::Item &record, formats::Pocket pocket,
												  std::uint16_t item, std::uint16_t registered, bool riding = false);

// The menu while it is open.
struct ItemMenu {
	std::uint16_t item = 0;
	std::vector<ItemChoice> choices;
	std::uint8_t cursor = 0;
	std::vector<std::uint16_t> sounds;  // asked for by the last step
	bool operator==(const ItemMenu &) const = default;
};

// A menu of this many entries or more goes round from one end to the other; a shorter one stops at its ends.
inline constexpr std::uint8_t kItemMenuWrapsFrom = 4;

// One frame: Up and Down move the cursor (kItemMenuWrapsFrom); Confirm returns the cursor's entry and
// Cancel returns Cancel. Each, and a move, plays the bag's choice sound.
[[nodiscard]] std::optional<ItemChoice> stepItemMenu(ItemMenu &menu, const input::Actions &pressed);

// The records of every item, by item number, from pl_item_data.narc through the ARM9's item table (items.md).
[[nodiscard]] rom::Result<std::vector<formats::item::Item>> readItemRecords(const fs::Tree &tree);

// Each choice's label, by ItemChoice: its entry in the bag's bank (7): CHECK TAG, USE, CHECK, OPEN, WALK, GIVE,
// TRASH, REGISTER, DESELECT, CANCEL.
inline constexpr std::array<std::uint16_t, 10> kItemChoiceLabels{4, 0, 16, 96, 6, 3, 1, 2, 18, 8};

// The menu's art: the menu frame (MenuArt, Plain) with the bag's colour row 3 as the window's colours; the labels and
// bank 7's entry 42, "<item> is selected.", whose buffer 0 takes the item's name; the description box's frame
// (MessageArt); the item records.
inline constexpr std::uint16_t kSelectedEntry = 42;
struct ItemMenuArt {
	MenuArt window;
	std::array<std::vector<std::uint16_t>, kItemChoiceLabels.size()> labels;
	formats::Message selected;
	MessageArt box;
	std::vector<formats::item::Item> records;
};
[[nodiscard]] rom::Result<ItemMenuArt> readItemMenuArt(const fs::Tree &tree, std::span<const std::uint16_t> bagColors,
													   std::size_t glyphs);

// The menu's window: x 24 and 7 tiles wide (Berries: 23 and 8), 2 tiles an entry, its last row tile row 22; the frame
// a tile round it. The entries at the window's x 8, 16 pixels apart, the cursor at x 0, in colours 1 and 2.
inline constexpr std::uint32_t kItemMenuColumn = 24, kItemMenuWidth = 7, kItemMenuEnd = 23, kItemMenuTextX = 8;
// The description box's window: tile (6, 19), 14 x 4 (Berries: 13 wide), in the message box's frame.
inline constexpr MessageWindow kSelectedWindow{6, 14};
// Draws `message` in the description box over the bag's picture `out` (drawn without its description), its buffer 0
// being `buffer0`.
void drawBagMessage(render::Picture &out, const ItemMenuArt &art, const formats::Font &font, const formats::Message &message,
					formats::Pocket pocket, const std::vector<std::uint16_t> &buffer0);
// Draws the menu over the bag's picture `out` (drawn without its description): the description box with `selected`
// (its buffer 0 being `itemName`) and the menu's window.
void drawItemMenu(render::Picture &out, const ItemMenuArt &art, const formats::Font &font, const ItemMenu &menu,
				  formats::Pocket pocket, const std::vector<std::uint16_t> &itemName);

}  // namespace pt::apps
