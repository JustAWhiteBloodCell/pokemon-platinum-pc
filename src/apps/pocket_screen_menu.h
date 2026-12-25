// The field bag's item menu: what Confirm on an item opens (pocket-screen.md, The item menu).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "formats/item.h"
#include "formats/save.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "apps/menu_window.h"
#include "apps/pocket_screen.h"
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
// OPEN for the Poffin Case, WALK for the Bicycle while `riding`, USE otherwise); GIVE and, outside TMs & HMs, TRASH,
// unless the record says no; REGISTER when the record allows it, or DESELECT when `item` is `registered`; CANCEL.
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
// The mouse on it (controls.md): a click on an entry puts the cursor there and presses Confirm.
[[nodiscard]] input::Actions pointedItemMenu(ItemMenu &menu, input::Actions pressed, const input::Pointer &pointer);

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
	formats::Message howMany, ask, thrown;  // TRASH's (kHowManyEntry, kAskEntry, kThrownEntry)
	std::vector<std::vector<std::uint16_t>> names, plurals;  // the items' names (banks 392 and 394)
	std::vector<std::uint16_t> times, yes, no;  // the counter's sign (bank 7's entry 84), YES and NO (bank 361)
	// The counter's arrows: graphic/shop_gra.narc's cells 5 and tiles 4 (cell 0 up, the last down), colours 10.
	PocketArt::Sprite arrows;
	formats::g2d::Palettes arrowColors;
};
[[nodiscard]] rom::Result<ItemMenuArt> readItemMenuArt(const fs::Tree &tree, std::span<const std::uint16_t> bagColors,
													   std::size_t glyphs);

// The menu's window: x 24 and 7 tiles wide (Berries: 23 and 8), 2 tiles an entry, its last row tile row 22; the frame
// a tile round it. The entries at the window's x 8, 16 pixels apart, the cursor at x 0, in colours 1 and 2.
inline constexpr std::uint32_t kItemMenuColumn = 24, kItemMenuWidth = 7, kItemMenuEnd = 23, kItemMenuTextX = 8;
// The description box's window: tile (6, 19), 14 x 4 (Berries: 13 wide), in the message box's frame.
inline constexpr MessageWindow kSelectedWindow{6, 14};
// A message shown in the bag until Confirm or Cancel: its buffer 0 the player's name, buffer 1 the item's.
struct BagMessage {
	formats::Message message;
	std::vector<std::uint16_t> item;
	bool quiet = false;                 // closing plays no sound
	std::optional<std::uint16_t> used;  // closing uses one of this item up
	bool itemFirst = false;             // the item's name is buffer 0
};
// Draws `message` in the description box over the bag's picture `out` (drawn without its description), its buffers 0
// and 1 being `buffer0` and `buffer1`.
void drawBagMessage(render::Picture &out, const ItemMenuArt &art, const formats::Font &font, const formats::Message &message,
					formats::Pocket pocket, const std::vector<std::uint16_t> &buffer0,
					const std::vector<std::uint16_t> &buffer1 = {});
// Draws the menu over the bag's picture `out` (drawn without its description): the description box with `selected`
// (its buffer 0 being `itemName`) and the menu's window.
void drawItemMenu(render::Picture &out, const ItemMenuArt &art, const formats::Font &font, const ItemMenu &menu,
				  formats::Pocket pocket, const std::vector<std::uint16_t> &itemName);

// TRASH (pocket-screen.md, Trash): the count asked for in the bag's box (bank 7's entry 52) with the counter, the
// question (54) printed in the full message box, YES/NO, and the answer (53).
inline constexpr std::uint16_t kHowManyEntry = 52, kThrownEntry = 53, kAskEntry = 54;
inline constexpr std::uint16_t kItemPluralBank = 394;  // the items' names for a count other than 1
inline constexpr std::uint16_t kCountSound = 0x638;     // the counter's change
inline constexpr std::uint16_t kCountStep = 10;         // Left and Right
inline constexpr std::uint16_t kFirstDigit = 0x121;     // the font's 0, the digits after it
// The bag's printer (pocket-screen.md, Trash): a message prints as play's box does (printFrame) from
// max(0, L - kTrashLead) frames before the press that starts it (frame 1), its letters drawn from frame
// kTrashShownFrom; it is done L frames after its last letter.
inline constexpr std::uint8_t kTrashLead = 2, kTrashShownFrom = 3;
// A later page (field-menus.md, Giving an item) prints evenly: its letter k on frame kPageShownFrom + k x L after
// the press, line breaks and the first letter taking L too.
inline constexpr std::uint8_t kPageShownFrom = 2;
struct BagPrinting {
	MessageBox box;
	std::uint16_t frames = 0;  // since the press that started it
	std::uint8_t after = 0;    // frames since its last letter
	std::uint8_t shownFrom = kTrashShownFrom;
	bool even = false;  // a later page's
	bool operator==(const BagPrinting &) const = default;
};
// Starts a message's first page, or a later one (`later`), of `breaks` (lineBreaksOf) at `each` frames a letter (L).
void startBagPrinting(BagPrinting &printing, std::vector<bool> breaks, std::uint8_t each, bool later = false);
// One frame: a letter, or a frame more after the last. Returns the frames since the message was done, 0 before.
std::uint8_t bagPrintingFrame(BagPrinting &printing, std::uint8_t each);
// The letters drawn on this frame.
[[nodiscard]] std::size_t bagLettersShown(const BagPrinting &printing);

// Opening: the item menu stays until the counter shows, kTrashCounterAt frames after the A (frame 1); the box asks
// from the frame before.
enum class TrashStage : std::uint8_t { Opening, Counting, Asking, Choosing, Thrown };
inline constexpr std::uint16_t kTrashCounterAt = 11;
struct Trash {
	std::uint16_t item = 0, count = 1, most = 1;
	TrashStage stage = TrashStage::Opening;
	BagPrinting print;         // the question's or the answer's
	std::uint16_t frames = 0;  // Opening: since the A (frame 1); Counting: since the counter showed (frame 0)
	std::uint8_t cursor = 0;   // YES 0, NO 1
	std::vector<std::uint16_t> sounds;  // asked for by the last step
	bool operator==(const Trash &) const = default;
};
// After TRASH's messages are done (BagPrinting): the items go kTrashThrowAfter frames after the answer, and YES/NO
// opens kTrashYesNoAfter after the question.
inline constexpr std::uint8_t kTrashThrowAfter = 1, kTrashYesNoAfter = 2;
// What a step of TRASH ends in: back to the list, or the count to throw away now (the answer has printed).
enum class TrashEnd : std::uint8_t { Back, Throw };

// Opens TRASH on `item`, a stack of `most`: the counter, or for a stack of 1 the question at once.
[[nodiscard]] Trash openTrash(const ItemMenuArt &art, std::uint16_t item, std::uint16_t most, std::uint8_t each);
// The buffers of 53 and 54: the item's name (plural unless the count is 1) and the count's digits.
[[nodiscard]] MessageBuffers trashBuffers(const ItemMenuArt &art, const Trash &trash);
// One frame of TRASH. Counting: Up and Down change the count by 1, round from the most to 1; Left and Right by 10,
// stopping at 1 and the most; each change plays kCountSound; Confirm asks, Cancel goes back. Asking: the question
// prints at `each` frames a letter (L), then YES/NO opens. Choosing: Up and Down move the cursor, not round; YES
// prints the answer, and the count is thrown away when it is done; NO or Cancel goes back. Thrown: once the count is
// thrown away, Confirm or Cancel goes back, without a sound.
[[nodiscard]] std::optional<TrashEnd> stepTrash(Trash &trash, const ItemMenuArt &art, const input::Actions &pressed,
												std::uint8_t each);
// The mouse on it (controls.md): Counting, a click on an arrow presses Up or Down and one elsewhere Confirm; Choosing,
// a click on YES or NO puts the cursor there and presses Confirm; Asking and Thrown, a click presses Confirm.
[[nodiscard]] input::Actions pointedTrash(Trash &trash, input::Actions pressed, const input::Pointer &pointer);

// TRASH's picture over the bag's (drawn with an item chosen). Counting: bank 7's entry 52 in the description box, the
// counter's window at tile (24, 19), 7 x 4, in the menu frame, the sign and the count's 3 digits at the window's
// (16, 8), and the arrows centred at (220, 156) and (220, 180). Asking, Choosing and Thrown: the box's message in the
// full message box (tile (2, 19), 27 x 4) as far as it has printed; Choosing adds YES/NO, its window at tile (23, 13),
// 7 x 4.
inline constexpr std::uint32_t kCounterColumn = 24, kCounterRow = 19, kCounterWidth = 7, kCounterHeight = 4;
inline constexpr std::int64_t kCounterTextX = 16, kCounterTextY = 8;
inline constexpr std::array<std::int32_t, 2> kUpArrowAt{220, 156}, kDownArrowAt{220, 180};
// The arrows move out from those by kArrowBob's pixels in turn, kArrowBobFrames frames each, from the counter's
// first frame.
inline constexpr std::array<std::uint8_t, 4> kArrowBob{2, 3, 0, 1};
inline constexpr std::uint16_t kArrowBobFrames = 8;
inline constexpr std::uint32_t kTrashYesNoColumn = 23, kTrashYesNoRow = 13, kTrashYesNoWidth = 7;
inline constexpr std::size_t kCountDigits = 3;
void drawTrash(render::Picture &out, const ItemMenuArt &art, const formats::Font &font, const Trash &trash,
			   formats::Pocket pocket);

}  // namespace pt::apps
