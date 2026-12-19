#pragma once

#include <vector>

#include "apps/box_screen.h"
#include "apps/menu_window.h"
#include "formats/text.h"
#include "render/types.h"

// The box screen's picture (docs/design/boxes.md, The picture): not the game's yet. It is drawn in a menu window
// with the game's font, its labels and messages: the party's names or the box's slots, the menu, the box chooser,
// the message and YES/NO.
namespace pt::apps {

// The labels of bank 18 it shows (read from the bank: "BOX 1" to "BOX 18", then the menu's words).
inline constexpr std::size_t kBoxNameLabel = 6, kMoveLabel = 58, kPlaceLabel = 59, kShiftLabel = 60,
							 kGiveLabel = 70, kTakeLabel = 71, kSwitchLabel = 73, kBagLabel = 74,
							 kWithdrawLabel = 62, kStoreLabel = 63, kReleaseLabel = 66, kCancelLabel = 67,
							 kYesLabel = 78, kNoLabel = 79, kSetLeftLabel = 76, kSetRightLabel = 77,
							 kJumpLabel = 24, kTitleCancelLabel = 27;
// Compare's labels: its stats page's rows (NATURE, Lv., then the six stats) and its moves page's header; and the
// message an egg's side shows.
inline constexpr std::size_t kCompareRowsLabel = 35, kCompareRows = 8, kCompareMovesLabel = 43;
inline constexpr std::uint8_t kCompareEggMessage = 44;

struct BoxLook {
	const MenuArt *art = nullptr;
	const formats::Font *font = nullptr;
	const std::vector<formats::Message> *species = nullptr;   // bank 412
	const std::vector<formats::Message> *labels = nullptr;    // bank 18
	const std::vector<formats::Message> *messages = nullptr;  // bank 19
	const std::vector<formats::Message> *moves = nullptr;     // move names, bank 648; compare's moves page
	const std::vector<formats::Message> *natures = nullptr;   // nature names, by nature; none drawn when null
};

[[nodiscard]] render::Picture boxPicture(const BoxLook &look, const BoxScreen &screen);
// What the pointer is over on that picture, by the places it draws things at (BoxScreen::pointed); none.
[[nodiscard]] std::optional<BoxSpot> boxSpotAt(const BoxScreen &screen, const input::Pointer &pointer);

}  // namespace pt::apps
