#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "apps/menu_window.h"
#include "apps/party_screen.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"
#include "rom/rom.h"

// Command 404's party screen, the contest's pick (field-menus.md, The contest's pick): each panel shows bank 453's
// able or unable label where the HP is, and A on a member asks what to do with it in a smaller box, with ENTER (for
// an able member), SUMMARY and CANCEL in a menu at the screen's bottom right. Command 656's Day Care pick (party
// screen mode 18) uses the same question and menu with entry 0x97 for ENTER and no labels: the panels show the HP.

namespace pt::apps {

// Bank 453 (kPartyBank): the panels' labels, the question with the member's name in buffer 0, and the menu's items.
inline constexpr std::uint16_t kAbleEntry = 0xB4, kUnableEntry = 0xB5, kDoWhatEntry = 0x25;
inline constexpr std::uint16_t kEnterEntry = 0x9A, kSummaryEntry = 0x92, kContestCancelEntry = 0x98, kStoreEntry = 0x97;
// The menu's window is 12 tiles wide, two rows of tiles an item, its frame at the screen's bottom right.
inline constexpr std::uint32_t kContestMenuColumns = 12;
// The question's window in the message box: 13 tiles from tile column 2.
inline constexpr std::uint32_t kDoWhatColumns = 13;

struct ContestArt {
	std::vector<std::uint16_t> able, unable, enter, summary, cancel, store;
	formats::Message doWhat;
};
[[nodiscard]] rom::Result<ContestArt> readContestArt(const fs::Tree &tree, const formats::Font &font);

enum class ContestItem : std::uint8_t { Enter, Summary, Cancel };
// The menu over the screen for member `member`, its cursor on its first item.
struct ContestMenu {
	std::uint8_t member = 0;
	bool able = false;
	std::uint8_t cursor = 0;
	bool dayCare = false;  // 656's: the first item is kStoreEntry's
	bool operator==(const ContestMenu &) const = default;
};
// ENTER, SUMMARY and CANCEL for an able member; SUMMARY and CANCEL for another.
[[nodiscard]] std::vector<ContestItem> contestItems(bool able);
// One frame of the menu: Up and Down move the cursor round the items, Confirm takes the item under it and Cancel is
// CANCEL. Returns the item taken, if any; `moved`, whether the cursor moved.
[[nodiscard]] std::optional<ContestItem> stepContestMenu(ContestMenu &menu, const input::Actions &pressed, bool &moved);
// The items' words, in order; with `dayCare` the first is kStoreEntry's.
[[nodiscard]] std::vector<std::vector<std::uint16_t>> contestRows(const ContestArt &art, bool able, bool dayCare = false);

// The menu: `frame`'s window (the YES/NO menu's, MenuStyle::Plain) in the party's font and colours 1 and 2 of its
// colour row 0, kContestMenuColumns wide and two rows of tiles an item; the cursor's arrow at the window's left,
// the items 8 pixels on.
[[nodiscard]] render::Picture contestMenuPicture(const MenuArt &frame, const PartyArt &party,
												 std::span<const std::vector<std::uint16_t>> rows, std::uint8_t cursor);
// The able or unable label in each member's panel where its HP would be (members' `able`), at tile (6, 4) from its
// place, in the names' colours.
void drawContestLabels(render::Picture &out, const PartyArt &party, const ContestArt &art,
					   std::span<const std::optional<PartyMemberShown>> members);
// The question for `name` in the message box, its window kDoWhatColumns wide.
void drawContestQuestion(render::Picture &out, const PartyArt &party, const ContestArt &art,
						 const std::vector<std::uint16_t> &name);

}  // namespace pt::apps
