#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "apps/menu_window.h"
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

// The prompts: bank 422, entry 0 for the player, 3 for the rival, 1 for a Pokémon's nickname (its buffer 0 the species'
// name; script-commands/100-199.md, Command 187).
inline constexpr std::uint16_t kNamingBank = 422, kPlayerPrompt = 0, kPokemonPrompt = 1, kRivalPrompt = 3;
// 625's prompt, for the naming kind 6 (likely: the game's screen for 625, looked at once, shows this entry's text).
inline constexpr std::uint16_t kStonePrompt = 6;
inline constexpr std::size_t kNameLength = 7;
// The three pages' key rows, by offset in the ARM9 code, five rows of 13 character codes each (intro.md, Keys).
inline constexpr std::size_t kNamingPages = 3, kKeyRows = 5, kKeyColumns = 13;
inline constexpr std::array<std::array<std::uint32_t, kKeyRows>, kNamingPages> kKeyRowAt{{
	{0xF261C, 0xF2638, 0xF2654, 0xF25C8, 0xF2600},
	{0xF268C, 0xF26A8, 0xF27F8, 0xF26FC, 0xF27C0},
	{0xF2734, 0xF276C, 0xF2788, 0xF27A4, 0xF27DC}}};
using NamingKeys = std::array<std::array<std::array<std::uint16_t, kKeyColumns>, kKeyRows>, kNamingPages>;

// The keys from the ARM9 code.
[[nodiscard]] rom::Result<NamingKeys> readNamingKeys(rom::Bytes arm9);

// The button row's items over its 13 columns: the three pages' tabs, a gap the cursor skips, BACK and OK.
enum class NamingButton : std::uint8_t { Upper, Lower, Others, Gap, Back, Ok };
inline constexpr std::array<NamingButton, kKeyColumns> kButtonRow{
	NamingButton::Upper, NamingButton::Upper, NamingButton::Lower, NamingButton::Lower, NamingButton::Others,
	NamingButton::Others, NamingButton::Gap, NamingButton::Gap, NamingButton::Back, NamingButton::Back,
	NamingButton::Back, NamingButton::Ok, NamingButton::Ok};

// Row 0 is the button row, rows 1-5 the page's keys. The cursor starts on the first key, hidden. A name has at most
// `length` letters (kNameLength for a trainer, script::kNicknameLength for a Pokémon). With `emptyKeeps`, OK with no
// name closes the screen, the name then kept (a Pokémon's, script-commands/100-199.md, Command 187).
struct NamingScreen {
	std::uint8_t page = 0, column = 0, row = 1;
	bool cursorShown = false;
	std::vector<std::uint16_t> name{};  // character codes, at most `length`
	bool done = false;
	std::size_t length = kNameLength;
	bool emptyKeeps = false;
	bool operator==(const NamingScreen &) const = default;
};

// One press's effect. Directions move, wrapping, and on the button row go by item; Confirm types the key or uses the
// button; Cancel deletes the last letter; Menu puts the cursor on OK (the DS's START); Item shows the next page (the
// DS's SELECT). The first press only shows the cursor. OK with no name stays unless `emptyKeeps`: the game's default
// names for trainers are not drawn.
void stepNaming(NamingScreen &screen, input::Actions pressed, const NamingKeys &keys);

// The code a typed character gives: capitals, small letters and digits as the font has them (docs/re/text.md), and the
// space key's code; none for others, which the keys still give.
[[nodiscard]] std::optional<std::uint16_t> typedCode(char32_t c);
// A letter typed on the PC's keyboard (intro.md, Our screen): as the key with that code, wherever the cursor is.
void typeNaming(NamingScreen &screen, std::uint16_t code);

struct NamingArt {
	MenuArt menu;
	MessageArt box;
	formats::Font font;
	NamingKeys keys{};
	formats::Message playerPrompt, rivalPrompt, pokemonPrompt, stonePrompt;
};

[[nodiscard]] rom::Result<NamingArt> readNamingArt(const fs::Tree &tree);

// Our screen (intro.md, Our screen): the name in a window at kNameWindowAt (wider about its middle for a longer name),
// the keyboard's window at kKeyboardAt with rows 16 pixels high and columns 16 wide from its (8, 8), and `prompt` in
// the field's message box at the bottom, its buffers filled from `buffers`.
inline constexpr std::array<std::int32_t, 2> kNameWindowAt{72, 0}, kKeyboardAt{8, 32};
[[nodiscard]] render::Picture namingPicture(const NamingArt &art, const NamingScreen &screen,
											const formats::Message &prompt, const MessageBuffers &buffers = {});

// The name window's place on our screen for a name of `length` letters: its left edge, width and height, at y 0.
struct NamingWindow {
	std::int32_t x = 0, width = 0, height = 0;
};
[[nodiscard]] NamingWindow namingNameWindow(std::size_t length);

// 187's screen (script-commands/100-199.md, Command 187): `frames` after it opens it is black, then fades in by
// sixteenths, and it takes keys from kNamingKeysFrom. After OK the game's top screen (the prompt: our rows from
// kPromptTop) darkens, then its bottom one (the rest), the screen closing kNamingClosing frames after OK. Levels are
// sixteenths toward black.
inline constexpr std::uint32_t kNamingKeysFrom = 73, kNamingClosing = 68;
inline constexpr std::int64_t kPromptTop = 144;
[[nodiscard]] std::uint8_t namingFadeIn(std::uint32_t frames);
struct NamingFadeOut {
	std::uint8_t prompt = 0, rest = 0;
	bool operator==(const NamingFadeOut &) const = default;
};
[[nodiscard]] NamingFadeOut namingFadeOut(std::uint32_t framesAfterOk);
// The picture darkened `level` sixteenths toward black (the DS's master brightness) on rows [top, bottom).
void darkenRows(render::Picture &out, std::uint8_t level, std::int64_t top, std::int64_t bottom);

}  // namespace pt::apps
