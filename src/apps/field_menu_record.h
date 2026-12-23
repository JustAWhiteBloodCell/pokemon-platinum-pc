#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "apps/menu_window.h"
#include "apps/play_message.h"
#include "formats/text.h"
#include "render/types.h"

// Command 278's link contest record (docs/design/field-menus.md, The contest record; script-commands/200-299.md,
// Commands 278 and 634): one window over the field with the player's placings in link contests, by category and
// place, until A or B.
namespace pt::apps {

// Bank 208: the title (buffer 0 the player's name), a line under it, the five categories' names, the four places'
// headings, then a cell's number in entry kRecordCells + 4 x category + place (buffer 0 the number).
inline constexpr std::uint16_t kRecordBank = 208, kRecordTitle = 0, kRecordSubtitle = 1, kRecordCategories = 2,
							   kRecordPlaces = 7, kRecordCells = 11;
inline constexpr std::size_t kRecordCategoryCount = 5, kRecordPlaceCount = 4;
using ContestRecordCounts = std::array<std::uint16_t, kRecordCategoryCount * kRecordPlaceCount>;

// The window: tile (1, 3), 30 x 17, its picture from its frame a tile up and left. Its numbers have at most 4 digits.
inline constexpr std::array<std::int32_t, 2> kRecordAt{0, 16};
inline constexpr std::uint32_t kRecordColumns = 30, kRecordRows = 17;
inline constexpr std::uint16_t kRecordMost = 9999;

// The window with the bank's texts in the message font and the message box's letter colours (1 and 2 of `text`): the
// title and the line under it centred, the categories at the left, the headings and the numbers right-aligned at
// their column.
[[nodiscard]] render::Picture contestRecordPicture(const MenuArt &art, const MessageArt &text, const formats::Font &font,
												   std::span<const formats::Message> bank,
												   const std::vector<std::uint16_t> &playerName,
												   const ContestRecordCounts &counts);

}  // namespace pt::apps
