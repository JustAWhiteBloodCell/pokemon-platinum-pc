#pragma once

// The Pokétch's panel (docs/design/poketch.md, The panel): shown at the side of the one picture over the field, given
// focus for the keys and the pad, and paged. The screen keeps whether it is shown and has focus, and what the apps
// that save nothing hold (the calculator's sum); what the game saves is the simulation's, which the screen asks to
// change.

#include <array>
#include <bitset>
#include <cstdint>
#include <span>
#include <vector>

#include "formats/text.h"
#include "input/controls.h"
#include "render/types.h"
#include "sim/clock.h"
#include "sim/watch.h"

namespace pt::apps {

// The calculator (app 1): whole numbers of up to kCalculatorDigits digits; past that, or dividing by 0, it shows an
// error until cleared. Its behaviour is our own, not compared with the game's.
inline constexpr std::size_t kCalculatorDigits = 10;
struct Calculator {
	std::int64_t shown = 0;   // what the display shows
	std::int64_t held = 0;    // the first number of the sum
	char op = 0;              // '+', '-', '*', '/', or 0 for none
	bool fresh = true;        // the next digit starts a new number
	bool error = false;
};
// Its buttons in rows of four, top to bottom: 7 8 9 / , 4 5 6 * , 1 2 3 - , 0 C = +.
inline constexpr std::array<char, 16> kCalculatorButtons{'7', '8', '9', '/', '4', '5', '6', '*',
														 '1', '2', '3', '-', '0', 'C', '=', '+'};
// One button pressed.
void press(Calculator &calculator, char button);

// The memo pad (app 2): a drawing of kMemoColumns by kMemoRows dots, with a pen and an eraser. With focus the keys
// work the pen: Up from the buttons goes onto the drawing, where the directions move the pen, Confirm draws or erases
// under it, and Down past the bottom row goes back to the buttons. The mouse draws or erases while its button is held
// over the drawing. Kept nowhere: our own, as the game keeps none (poketch.md).
inline constexpr std::size_t kMemoColumns = 40, kMemoRows = 32;
struct Memo {
	std::bitset<kMemoColumns * kMemoRows> dots;
	bool eraser = false;
	bool onDrawing = false;  // the keys work the pen, not the buttons
	std::uint8_t penX = kMemoColumns / 2, penY = kMemoRows / 2;
	[[nodiscard]] bool dot(std::size_t x, std::size_t y) const { return dots.test(y * kMemoColumns + x); }
};

struct PoketchScreen {
	bool shown = false;
	bool focused = false;     // the field takes no input while the panel has it
	std::uint8_t button = 0;  // the focus cursor on the shown app's buttons
	Calculator calculator;
	Memo memo;
};

// What a step asks of the game, which keeps it in the saved state: to page, which way, and to set the pedometer to 0.
struct PoketchAsk {
	bool page = false;
	bool next = false;
	bool resetSteps = false;
	bool operator==(const PoketchAsk &) const = default;
};

// The panel's size in DS pixels; it stands at the picture's right edge, kPoketchTop down.
inline constexpr std::uint32_t kPoketchWidth = 96, kPoketchHeight = 120, kPoketchTop = 24;

// One step: `watch` shows the panel, gives it focus, then hides it; Cancel with focus gives it back to the field; the
// next and previous app actions page while it is shown. With focus, directions move the cursor over the shown app's
// buttons and Confirm presses one; the mouse over the panel (`pointer`, over a picture of one DS screen) points and a
// click presses. Paging leaves the cursor on the first button. Nothing happens before the Pokétch is given.
[[nodiscard]] PoketchAsk stepPoketch(PoketchScreen &screen, const input::Actions &pressed, const sim::watch::Watch &watch,
									 const input::Pointer &pointer = {});

// A party member as the Pokémon list (app 4) shows it.
struct PoketchMember {
	std::vector<std::uint16_t> name;  // character codes
	std::uint16_t hp = 0, maxHp = 0;
	bool item = false;  // holds one
	bool egg = false;
};

// What the panel shows besides the watch: the apps' names (bank 457 by app number, as character codes), the time and
// the party.
struct PoketchText {
	std::vector<std::vector<std::uint16_t>> appNames;
	sim::clock::Moment now;
	std::vector<PoketchMember> party;
};

// The panel: a frame with the shown app's name over the app's face. An app with no face yet says so.
[[nodiscard]] render::Picture poketchPicture(const formats::Font &font, const PoketchScreen &screen,
											 const sim::watch::Watch &watch, const PoketchText &text);

}  // namespace pt::apps
