#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "apps/menu_window.h"
#include "apps/play.h"
#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "input/controls.h"
#include "render/types.h"
#include "sim/options.h"

// The options screen (docs/design/options.md): its rows, choices, the question on leaving, and its picture.
namespace pt::apps {

// The art (options.md, The screen): graphic/config_gra.narc member 0's colours, member 1's tiles and member 2's screen
// (the cursor's bar); the rows' window (pl_winframe member 0, MenuStyle::Plain); the help line's message box in each
// frame (readMessageArt for frames 0-19); pl_font member 0; bank 220.
struct OptionsArt {
	std::vector<std::uint16_t> colors;
	formats::g2d::Tiles tiles;
	formats::g2d::Screen bar;
	MenuArt menu;
	std::array<MessageArt, kFrameStyles> boxes;
	formats::Font font;
	std::vector<formats::Message> words;
};
inline constexpr std::uint16_t kOptionsBank = 220;
[[nodiscard]] rom::Result<OptionsArt> readOptionsArt(const fs::Tree &tree);

// The screen while it is open.
struct OptionsScreen {
	sim::options::Options start, now;
	std::uint8_t row = 0;
	std::optional<std::uint16_t> question;  // frames since the question began, while it is shown
	std::optional<std::uint8_t> asking;     // the YES/NO cursor, once the question is out
	std::optional<bool> kept;            // set as the screen closes: whether the changes are kept
	std::vector<std::uint16_t> sounds;   // played this frame
	// The engine's own: item asks for the controls screen (controls.md), and the hint saying so in the title's bar,
	// in the font's codes; with no hint the screen is the game's.
	bool controlsAsked = false;
	std::vector<std::uint16_t> hint;
	bool operator==(const OptionsScreen &) const = default;
};
inline constexpr std::uint16_t kOptionsMoveSound = 0x5DC, kOptionsKeepSound = 0x61B;
// The question prints a letter every letterFrames of the chosen text speed; YES/NO comes this many frames after its
// last letter's wait (options.md, Leaving).
inline constexpr std::uint16_t kOptionsAskAfter = 7;

[[nodiscard]] OptionsScreen openOptionsScreen(std::uint16_t word);

// One frame. Up and Down move between the rows, Left and Right change the row's setting. Confirm on Close, or Cancel,
// closes: at once with nothing changed, else after the question, YES keeping the changes and NO or Cancel dropping
// them. Keys wait while the question prints; YES/NO's cursor does not wrap. Sound 0x5DC for each move, change and
// answer and for leaving unchanged; YES adds 0x61B (options.md, Sounds). Item, outside the question, sets
// controlsAsked for the caller to take.
void stepOptionsScreen(OptionsScreen &screen, const input::Actions &pressed);

// The options word after the screen closed: the changes, or `word` as it was.
[[nodiscard]] std::uint16_t optionsWordAfter(const OptionsScreen &screen, std::uint16_t word);

// The screen, 256 x 192, opaque: the backdrop, the title, the rows with the chosen values in the window's colours 3
// and 4, the bar on the cursor's row, the help line in the chosen frame, and YES/NO while asking; the hint, if any,
// at the bar's right end.
[[nodiscard]] render::Picture optionsPicture(const OptionsArt &art, const OptionsScreen &screen);

}  // namespace pt::apps
