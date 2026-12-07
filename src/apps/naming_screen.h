#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "apps/field_menu.h"
#include "apps/play.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"
#include "rom/bytes.h"
#include "rom/rom.h"

// The naming screen that asks for the player's and the rival's names (docs/design/intro.md, docs/re/intro.md): the
// game's keys and its rules for the cursor, on one screen of our own with the game's prompt box under it.
namespace pt::apps {

// The prompts: bank 422, entry 0 for the player, 3 for the rival.
inline constexpr std::uint16_t kNamingBank = 422, kPlayerPrompt = 0, kRivalPrompt = 3;
inline constexpr std::size_t kNameLength = 7;
// The three pages' key rows in the ARM9 code, five rows of 13 character codes each (intro.md, Keys).
inline constexpr std::size_t kNamingPages = 3, kKeyRows = 5, kKeyColumns = 13;
inline constexpr std::array<std::array<std::uint32_t, kKeyRows>, kNamingPages> kKeyRowAt{{
	{0x020F261C, 0x020F2638, 0x020F2654, 0x020F25C8, 0x020F2600},
	{0x020F268C, 0x020F26A8, 0x020F27F8, 0x020F26FC, 0x020F27C0},
	{0x020F2734, 0x020F276C, 0x020F2788, 0x020F27A4, 0x020F27DC}}};
using NamingKeys = std::array<std::array<std::array<std::uint16_t, kKeyColumns>, kKeyRows>, kNamingPages>;

// The keys from the ARM9 code, loaded at `ramAddress`.
[[nodiscard]] rom::Result<NamingKeys> readNamingKeys(rom::Bytes arm9, std::uint32_t ramAddress);

// The button row's items over its 13 columns: the three pages' tabs, a gap the cursor skips, BACK and OK.
enum class NamingButton : std::uint8_t { Upper, Lower, Others, Gap, Back, Ok };
inline constexpr std::array<NamingButton, kKeyColumns> kButtonRow{
	NamingButton::Upper, NamingButton::Upper, NamingButton::Lower, NamingButton::Lower, NamingButton::Others,
	NamingButton::Others, NamingButton::Gap, NamingButton::Gap, NamingButton::Back, NamingButton::Back,
	NamingButton::Back, NamingButton::Ok, NamingButton::Ok};

// Row 0 is the button row, rows 1-5 the page's keys. The cursor starts on the first key, hidden.
struct NamingScreen {
	std::uint8_t page = 0, column = 0, row = 1;
	bool cursorShown = false;
	std::vector<std::uint16_t> name;  // character codes, at most kNameLength
	bool done = false;
};

// One press's effect. Directions move, wrapping, and on the button row go by item; Confirm types the key or uses the
// button; Cancel deletes the last letter; Menu puts the cursor on OK (the DS's START); Item shows the next page (the
// DS's SELECT). The first press only shows the cursor. OK with no name stays: the game's default names are not drawn.
void stepNaming(NamingScreen &screen, input::Actions pressed, const NamingKeys &keys);

// The code a typed character gives: capitals, small letters and digits as the font has them (docs/re/text.md), and the
// space key's 0x1DE; none for others, which the keys still give.
[[nodiscard]] std::optional<std::uint16_t> typedCode(char32_t c);
// A letter typed on the PC's keyboard (intro.md, Our screen): as the key with that code, wherever the cursor is.
void typeNaming(NamingScreen &screen, std::uint16_t code);

struct NamingArt {
	MenuArt menu;
	MessageArt box;
	formats::Font font;
	NamingKeys keys{};
	formats::Message playerPrompt, rivalPrompt;
};

[[nodiscard]] rom::Result<NamingArt> readNamingArt(const fs::Tree &tree);

// Our screen (intro.md, Our screen): the name in a window at kNameWindowAt, the keyboard's window at kKeyboardAt with
// rows 16 pixels high and columns 16 wide from its (8, 8), and the prompt in the field's message box at the bottom.
inline constexpr std::array<std::int32_t, 2> kNameWindowAt{72, 0}, kKeyboardAt{8, 32};
[[nodiscard]] render::Picture namingPicture(const NamingArt &art, const NamingScreen &screen, bool rival);

}  // namespace pt::apps
