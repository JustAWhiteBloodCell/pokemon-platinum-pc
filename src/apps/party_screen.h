#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "apps/play.h"
#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "render/types.h"

// The party screen of the field menu (docs/design/field-menus.md, Party screen), on the one screen: the DS's upper
// screen of the game's. Pictures only.
namespace pt::apps {

// graphic/pl_plist_gra.narc: member 15's tiles, member 16's colours, member 17's screen behind the panels (BG
// layer 3) and member 22's sheet of panel pieces (copied into BG layer 2).
// The words and letters: pl_font.narc member 0 (the font) and member 4 (the small digits: 0-9, the slash, the level
// sign), bank 453's CANCEL (1), gender signs (27 male, 28 female) and the prompt (29); the message box's art.
struct PartyArt {
	formats::g2d::Tiles tiles;
	formats::g2d::Palettes colors;
	formats::g2d::Screen back, pieces;
	formats::Font font;
	formats::g2d::Tiles digits;
	std::vector<std::uint16_t> cancel, male, female, prompt;
	MessageArt box;
};
inline constexpr std::uint16_t kPartyBank = 453, kCancelEntry = 1, kMaleEntry = 27, kFemaleEntry = 28, kPromptEntry = 29;
[[nodiscard]] rom::Result<PartyArt> readPartyArt(const fs::Tree &tree);

// The six panels' places, in tiles: two columns, the right one a tile lower, six tiles apart; each 16 x 6.
inline constexpr std::array<std::array<std::uint8_t, 2>, 6> kPartyPanels{{{0, 0}, {16, 1}, {0, 6}, {16, 7}, {0, 12}, {16, 13}}};

// A member as its panel shows it.
struct PartyMemberShown {
	std::vector<std::uint16_t> name;
	std::optional<bool> female;  // none: no sign
	std::uint8_t level = 1;
	std::uint16_t hp = 0, maxHp = 0;
	bool operator==(const PartyMemberShown &) const = default;
};

// What a panel shows: no member, or a member with its HP's colour class (the HP box's rule: 0 none, 1 red, 2
// yellow, 3 and 4 green).
struct PartyPanel {
	bool member = false;
	bool chosen = false;  // the cursor's
	std::uint8_t hpClass = 4;
};

// BG layers 3 and 2 of the party screen, 256 x 192, opaque: member 17's screen, then each panel's piece of member 22,
// a member's at (0, 0) in the sheet for the first panel and (0, 6) for the others, in colour row 3 + panel, an empty
// one's at (0, 12) as it is. A member's row is member 16's row 3, plus 4 for the cursor's and 2 for a fainted one,
// with entries 9-12 from row 3, 4 or 5 by its HP class (green, yellow, red).
[[nodiscard]] render::Picture partyBackground(const PartyArt &art, std::span<const PartyPanel, 6> panels);

// The party screen's background with each member's panel and words (BG layer 1): in tiles from the panel's place, the
// name at (6, 1) and its gender sign 64 pixels on, the level at (0, 4) (the sign at pixel (5, 2), three digits from 21),
// the HP at (7, 4) (now right-aligned in three digits from pixel 4, the slash at 28, the full HP from 36, all 2 down)
// and the HP bar at (8, 3), 48 pixels wide; the panel at `cursor` chosen. Over them (BG layer 0), the message box's
// frame around a window of 20 x 2 tiles at tile (2, 21), with the prompt.
[[nodiscard]] render::Picture partyPicture(const PartyArt &art, std::span<const std::optional<PartyMemberShown>> members,
										   std::uint8_t cursor);

}  // namespace pt::apps
