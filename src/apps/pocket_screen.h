#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "input/controls.h"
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
};

// Opens the screen where `memory` left it, each place fitted to the pocket's list now.
[[nodiscard]] PocketScreen openPocketScreen(const PocketMemory &memory, const sim::bag::Bag &bag);

// The list index the cursor is on: 1 to the item count for an item, the count + 1 for CLOSE BAG.
[[nodiscard]] constexpr std::uint16_t pocketIndex(const PocketPlace &place) { return place.scroll + place.row; }

// One frame of the open screen: Up and Down move the cursor within the list's items and CLOSE BAG, scrolling the list
// to keep its margin; Left and Right change the pocket, round from one end to the other; Cancel, or Confirm on CLOSE
// BAG, closes it. Returns the item Confirm chose.
[[nodiscard]] std::optional<std::uint16_t> stepPocketScreen(PocketScreen &screen, const sim::bag::Bag &bag,
															const input::Actions &pressed);

}  // namespace pt::apps
