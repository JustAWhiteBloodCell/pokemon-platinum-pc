// The Pokétch's panel (docs/design/poketch.md, The panel): showing, focus and paging, and the digital watch's face, on
// synthetic state.
#include <cstdio>

#include "apps/poketch_screen.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace {

using input::Action;

input::Actions press(Action action) {
	input::Actions out;
	out.set(static_cast<std::size_t>(action));
	return out;
}

// Before 305 nothing shows; then watch shows, focuses and hides; Cancel gives focus back; paging asks the game.
void showing() {
	sim::watch::Watch w;
	apps::PoketchScreen s;
	(void)apps::stepPoketch(s, press(Action::Watch), w);
	PT_CHECK(!s.shown);
	w.given = true;
	(void)apps::stepPoketch(s, press(Action::Watch), w);
	PT_CHECK(s.shown && !s.focused);
	(void)apps::stepPoketch(s, press(Action::Watch), w);
	PT_CHECK(s.shown && s.focused);
	(void)apps::stepPoketch(s, press(Action::Cancel), w);
	PT_CHECK(s.shown && !s.focused);
	const apps::PoketchAsk next = apps::stepPoketch(s, press(Action::WatchNext), w);
	const apps::PoketchAsk back = apps::stepPoketch(s, press(Action::WatchBack), w);
	PT_CHECK(next.page && next.next && back.page && !back.next);
	(void)apps::stepPoketch(s, press(Action::Watch), w);
	(void)apps::stepPoketch(s, press(Action::Watch), w);
	PT_CHECK(!s.shown && !s.focused);
	PT_CHECK(!apps::stepPoketch(s, press(Action::WatchNext), w).page);  // hidden: no paging
}

std::array<std::uint8_t, 4> pixel(const render::Picture &p, std::size_t x, std::size_t y) {
	const std::size_t at = (y * p.extent.width + x) * render::kRgbaBytes;
	return {p.rgba[at], p.rgba[at + 1], p.rgba[at + 2], p.rgba[at + 3]};
}

// 12:34 on the digital watch: the first digit, 1, has its right strokes and not its left.
void digitalWatch() {
	const formats::Font font;
	sim::watch::Watch w;
	w.given = true;
	apps::PoketchText text;
	text.now.hour = 12;
	text.now.minute = 34;
	const render::Picture p = apps::poketchPicture(font, {.shown = true}, w, text);
	PT_CHECK(p.extent.width == apps::kPoketchWidth && p.extent.height == apps::kPoketchHeight);
	// The face is 84 wide from x 6, the four digits and colon 74, so the first digit starts at x 11, y 51.
	const auto face = pixel(p, 7, 21);
	PT_CHECK(pixel(p, 11 + 13, 51 + 5) != face);  // the upper right stroke
	PT_CHECK(pixel(p, 11, 51 + 5) == face);       // no upper left stroke
	PT_CHECK(pixel(p, 11 + 7, 51 + 1) == face);   // no top stroke
	// An app with no face yet is not drawn as the watch.
	w.shown = sim::watch::App::Calculator;
	PT_CHECK(pixel(apps::poketchPicture(font, {.shown = true}, w, text), 11 + 13, 51 + 5) == face);
}

}  // namespace

int main() {
	showing();
	digitalWatch();
	return test::finish("poketch_screen_test");
}
