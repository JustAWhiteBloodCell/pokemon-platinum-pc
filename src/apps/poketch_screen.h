#pragma once

// The Pokétch's panel (docs/design/poketch.md, The panel): shown at the side of the one picture over the field, given
// focus for the keys and the pad, and paged. The screen keeps whether it is shown and has focus; what the game
// saves (the app on screen) is the simulation's, which the screen asks to change.

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "formats/text.h"
#include "input/controls.h"
#include "render/types.h"
#include "sim/clock.h"
#include "sim/watch.h"

namespace pt::apps {

struct PoketchScreen {
	bool shown = false;
	bool focused = false;  // the field takes no input while the panel has it
};

// What a step asks of the game: to page, and which way. Paging changes the saved state, so the caller plays it
// (sim::watch::page through Game).
struct PoketchAsk {
	bool page = false;
	bool next = false;
};

// One step: `watch` shows the panel, gives it focus, then hides it; Cancel with focus gives it back to the field; the
// next and previous app actions page while it is shown. Nothing happens before the Pokétch is given.
[[nodiscard]] PoketchAsk stepPoketch(PoketchScreen &screen, const input::Actions &pressed, const sim::watch::Watch &watch);

// The panel's size in DS pixels; it stands at the picture's right edge, kPoketchTop down.
inline constexpr std::uint32_t kPoketchWidth = 96, kPoketchHeight = 120, kPoketchTop = 24;

// What the panel shows besides the watch: the apps' names (bank 457 by app number, as character codes) and the time.
struct PoketchText {
	std::vector<std::vector<std::uint16_t>> appNames;
	sim::clock::Moment now;
};

// The panel: a frame with the shown app's name over the app's face. An app with no face yet says so.
[[nodiscard]] render::Picture poketchPicture(const formats::Font &font, const PoketchScreen &screen,
											 const sim::watch::Watch &watch, const PoketchText &text);

}  // namespace pt::apps
