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
#include "input/controls.h"
#include "render/types.h"

// The party screen of the field menu (docs/design/field-menus.md, Party screen), on the one screen: the DS's upper
// screen of the game's. Pictures only.
namespace pt::apps {

// graphic/pl_plist_gra.narc: member 15's tiles, member 16's colours, member 17's screen behind the panels (BG
// layer 3) and member 22's sheet of panel pieces (copied into BG layer 2).
// The words and letters: pl_font.narc member 0 (the font) and member 4 (the small digits: 0-9, the slash, the level
// sign), bank 453's CANCEL (1), gender signs (27 male, 28 female) and the prompt (29); the message box's art.
// A sprite's tiles and cells.
struct SpriteArt {
	formats::g2d::Tiles tiles;
	formats::g2d::Cells cells;
};

struct PartyArt {
	formats::g2d::Tiles tiles;
	formats::g2d::Palettes colors;
	formats::g2d::Screen back, pieces;
	formats::Font font;
	formats::g2d::Tiles digits;
	std::vector<std::uint16_t> cancel, male, female, prompt;
	MessageArt box;
	// The sprites (field-menus.md, Party screen): pl_plist_gra members 2 and 1 (the ball), 7 and 6 (the cursor), 11
	// and 10 (CANCEL's box), all in member 8's colours; the icons' cells (pl_poke_icon member 4), colours (member 0)
	// and the species' icon colour rows from the ARM9 code.
	SpriteArt ball, cursor, cancelBox;
	formats::g2d::Palettes spriteColors;
	formats::g2d::Cells iconCells;
	formats::g2d::Palettes iconColors;
	std::vector<std::uint8_t> iconRows;
	// The held-item mark (field-menus.md, Held items): members 20 (tiles) and 19 (cells: an item, Mail, a capsule)
	// in member 21's colours.
	SpriteArt heldMark;
	formats::g2d::Palettes markColors;
};
inline constexpr std::uint16_t kPartyBank = 453, kCancelEntry = 1, kMaleEntry = 27, kFemaleEntry = 28, kPromptEntry = 29;
[[nodiscard]] rom::Result<PartyArt> readPartyArt(const fs::Tree &tree);

// A species' icon: its two frames' tiles (pl_poke_icon member species + 7) and its colour row in member 0.
struct PartyIcon {
	formats::g2d::Tiles tiles;
	std::uint8_t row = 0;
};
// Eggs and forms are refused: their icons are not read yet (O49).
[[nodiscard]] rom::Result<PartyIcon> readPartyIcon(const fs::Tree &tree, const PartyArt &art, std::uint16_t species);

// The six panels' places, in tiles: two columns, the right one a tile lower, six tiles apart; each 16 x 6.
inline constexpr std::array<std::array<std::uint8_t, 2>, 6> kPartyPanels{{{0, 0}, {16, 1}, {0, 6}, {16, 7}, {0, 12}, {16, 13}}};

// The mouse on the members (controls.md, Party, bag, Pokédex, boxes, the trainer card): moving over a member's panel
// puts the cursor there; a click on one, or on CANCEL's box (the stop after the members), puts it there and presses
// Confirm. `members`: how many panels hold one.
// 477's CONFIRM box (party_screen_team.h): CANCEL's sprite a box higher, its centre here (a `guess`: the explainer did
// not find where the game draws it).
inline constexpr std::array<std::int32_t, 2> kConfirmBoxAt{232, 152};
// With `confirmRow` (477's team pick), CONFIRM's box (party_screen_team.h) is the stop after the members and
// CANCEL's the one after it.
[[nodiscard]] input::Actions pointedParty(std::uint8_t &cursor, std::size_t members, input::Actions pressed,
										  const input::Pointer &pointer, bool confirmRow = false);

// The mark of a member's held item: the mark's cell 0 for an item, 1 for Mail.
enum class HeldMark : std::uint8_t { None, Item, Mail };

// A member as its panel shows it.
struct PartyMemberShown {
	std::vector<std::uint16_t> name;
	std::optional<bool> female;  // none: no sign
	std::uint8_t level = 1;
	std::uint16_t hp = 0, maxHp = 0;
	std::uint16_t species = 0;  // for its icon
	HeldMark held = HeldMark::None;
	// Whether 404's pick may enter the contest (party_screen_contest.h), or an item makes it evolve (party_medicine.h),
	// shown in place of its HP; none elsewhere.
	std::optional<bool> able = std::nullopt;
	bool operator==(const PartyMemberShown &) const = default;
};
// The frame (0 or 1) a member's icon shows `frames` frames after the screen opened (field-menus.md, Party screen): it
// changes every 8 frames at full HP, 12 in the green, 24 in the yellow and 40 in the red; a fainted one holds 0.
[[nodiscard]] std::uint8_t partyIconFrame(const PartyMemberShown &member, std::uint32_t frames);

// What a panel shows: no member, or a member with its HP's colour class (the HP box's rule: 0 none, 1 red, 2
// yellow, 3 and 4 green).
struct PartyPanel {
	bool member = false;
	bool chosen = false;  // the cursor's
	std::uint8_t hpClass = 4;
	// No HP bar's box: its tile row drawn as the plain row under it (404's pick, as the game's pictures show it).
	bool noBar = false;
	bool marked = false;  // one of the two that change places (party_member.h)
	std::int32_t shift = 0;  // pixels to the right of its place
};

// A member's icon in `frame` (0 or 1) centred at (cx, cy), in its colour row.
void drawPartyIcon(render::Picture &out, const PartyArt &art, const PartyIcon &icon, std::uint8_t frame, std::int32_t cx,
				   std::int32_t cy);
// `label` in place of panel `panel`'s HP: ABLE! and its like, for a member with `able`.
void drawPanelLabel(render::Picture &out, const PartyArt &art, std::size_t panel, std::span<const std::uint16_t> label);
// The gender sign (bank 453's entry 27 or 28) at (x, y) in the panels' blue or red.
void drawGenderSign(render::Picture &out, const PartyArt &art, bool female, std::int64_t x, std::int64_t y);

// BG layers 3 and 2 of the party screen, 256 x 192, opaque: member 17's screen, then each panel's piece of member 22,
// a member's at (0, 0) in the sheet for the first panel and (0, 6) for the others, in colour row 3 + panel, an empty
// one's at (0, 12) as it is. A member's row is member 16's row 3, plus 4 for the cursor's and 2 for a fainted one,
// with entries 9-12 from row 3, 4 or 5 by its HP class (green, yellow, red).
// A marked one's row is 10.
[[nodiscard]] render::Picture partyBackground(const PartyArt &art, std::span<const PartyPanel, 6> panels);

// The party screen's background with each member's panel and words (BG layer 1): in tiles from the panel's place, the
// name at (6, 1) and its gender sign 64 pixels on, the level at (0, 4) (the sign at pixel (5, 2), three digits from 21),
// the HP at (7, 4) (now right-aligned in three digits from pixel 4, the slash at 28, the full HP from 36, all 2 down)
// and the HP bar at (8, 3), 48 pixels wide; the panel at `cursor` chosen. Over them (BG layer 0), the message box's
// frame around a window of 20 x 2 tiles at tile (2, 21), with the prompt. The sprites go between the layers as the
// game's priorities put them: CANCEL's box (lit on the cursor) under BG 1; the cursor's frame, the members' balls
// (open on the cursor) and their icons (`icons[n]`, in frame `frames[n]`) over it, then the held-item marks with
// their top left 8 below each icon's centre, where it sits unchosen. `prompt`, the box's words when not the art's;
// `picked`, the member at the cursor is picked: the cursor's frame takes the next colour row (grey for orange).
// `noPrompt`: the box is not drawn (404's question replaces it, field-menus.md, The contest's pick). `confirmRow`: the
// stop past the members is CONFIRM's (drawConfirmBox), CANCEL's box lit only on the stop after it. `change`: two members
// change places.
struct PartyChange {
	std::uint8_t from = 0;
	std::optional<std::uint8_t> to;  // none: it is being picked
	std::int32_t out = 0;            // with `to`: how far both panels are out at their column's side, in pixels
	bool framed = true;              // the cursor's frame shows, and the thin one round `from`
	bool marked = true;              // both panels are green
	bool operator==(const PartyChange &) const = default;
};
[[nodiscard]] render::Picture partyPicture(const PartyArt &art, std::span<const std::optional<PartyMemberShown>> members,
										   std::uint8_t cursor, std::span<const PartyIcon *const> icons = {},
										   std::array<std::uint8_t, 6> frames = {},
										   const std::vector<std::uint16_t> *prompt = nullptr, bool picked = false,
										   bool noPrompt = false, bool confirmRow = false,
										   const std::optional<PartyChange> &change = std::nullopt);

}  // namespace pt::apps
