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
	script::watch::Watch w;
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

apps::PoketchScreen shownScreen(bool focused) {
	apps::PoketchScreen out;
	out.shown = true;
	out.focused = focused;
	return out;
}

std::array<std::uint8_t, 4> pixel(const render::Picture &p, std::size_t x, std::size_t y) {
	const std::size_t at = (y * p.extent.width + x) * render::kRgbaBytes;
	return {p.rgba[at], p.rgba[at + 1], p.rgba[at + 2], p.rgba[at + 3]};
}

// 12:34 on the digital watch: the first digit, 1, has its right strokes and not its left.
void digitalWatch() {
	const formats::Font font;
	script::watch::Watch w;
	w.given = true;
	apps::PoketchText text;
	text.now.hour = 12;
	text.now.minute = 34;
	const render::Picture p = apps::poketchPicture(font, shownScreen(false), w, text);
	PT_CHECK(p.extent.width == apps::kPoketchWidth && p.extent.height == apps::kPoketchHeight);
	// The face is 84 by 94 from (6, 20), the four digits and colon 74 by 26, so the first digit starts at (11, 54).
	const auto face = pixel(p, 7, 21);
	PT_CHECK(pixel(p, 11 + 13, 54 + 5) != face);  // the upper right stroke
	PT_CHECK(pixel(p, 11, 54 + 5) == face);       // no upper left stroke
	PT_CHECK(pixel(p, 11 + 7, 54 + 1) == face);   // no top stroke
	// An app with no face yet is not drawn as the watch.
	w.shown = script::watch::App::TrainerCounter;
	PT_CHECK(pixel(apps::poketchPicture(font, shownScreen(false), w, text), 11 + 13, 54 + 5) == face);
}

// The calculator's sums, its limit and its errors.
// The face in the kept colour set: entry 4 the face, entry 1 the digits; without the ROM's art, the engine's colours.
void keptColours() {
	const formats::Font font;
	script::watch::Watch w;
	w.given = true;
	w.colour = 2;
	apps::PoketchArt art;
	art.colorSets[2][4] = 0x1F;          // pure red, 15-bit
	art.colorSets[2][1] = 0x1F << 10;    // pure blue
	apps::PoketchText text;
	text.now.hour = 12;
	const render::Picture plain = apps::poketchPicture(font, shownScreen(false), w, text);
	text.art = &art;
	const render::Picture p = apps::poketchPicture(font, shownScreen(false), w, text);
	PT_CHECK(pixel(p, 7, 21) == (std::array<std::uint8_t, 4>{255, 0, 0, 255}));
	PT_CHECK(pixel(p, 11 + 13, 54 + 5) == (std::array<std::uint8_t, 4>{0, 0, 255, 255}));  // a lit stroke
	PT_CHECK(pixel(plain, 7, 21) != pixel(p, 7, 21) && pixel(plain, 2, 2) == pixel(p, 2, 2));  // the case is kept
}

// 305's change: given in play, the panel is hidden for 5 steps, then black, then comes up by 4 sixteenths every 2
// steps to none at 18; a Pokétch held from the start shows at once.
void givenFade() {
	apps::PoketchFade fade;
	fade.step(false);
	fade.step(true);  // given: step 0
	std::vector<std::optional<std::uint8_t>> seen{fade.darkness()};
	for (int k = 1; k < 20; ++k) {
		fade.step(true);
		seen.push_back(fade.darkness());
	}
	PT_CHECK(!seen[0] && !seen[4] && seen[5] == std::uint8_t{16} && seen[11] == std::uint8_t{16});
	PT_CHECK(seen[12] == std::uint8_t{12} && seen[16] == std::uint8_t{4} && seen[18] == std::uint8_t{0});
	apps::PoketchFade held;
	held.step(true);
	PT_CHECK(held.darkness() == std::uint8_t{0});
	render::Picture p{{1, 1}, {200, 100, 40, 255}};
	apps::darkenPicture(p, 8);
	PT_CHECK((p.rgba == std::vector<std::uint8_t>{100, 50, 20, 255}));
}

void calculator() {
	apps::Calculator c;
	for (const char b : {'1', '2', '+', '3', '0', '='}) {
		apps::press(c, b);
	}
	PT_CHECK(c.shown == 42 && !c.error);
	for (const char b : {'*', '2', '-', '4', '='}) {
		apps::press(c, b);  // left to right: 42 x 2, then - 4
	}
	PT_CHECK(c.shown == 80);
	apps::press(c, '/');
	apps::press(c, '0');
	apps::press(c, '=');
	PT_CHECK(c.error);
	apps::press(c, '5');
	PT_CHECK(c.error);  // until cleared
	apps::press(c, 'C');
	PT_CHECK(!c.error && c.shown == 0);
	for (int k = 0; k < 12; ++k) {
		apps::press(c, '9');
	}
	PT_CHECK(c.shown == 9'999'999'999);  // ten digits at most
	apps::press(c, '*');
	apps::press(c, '9');
	apps::press(c, '=');
	PT_CHECK(c.error);
}

// With focus, the directions move over the calculator's buttons and Confirm presses; the mouse points and clicks.
void buttons() {
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::Calculator;
	apps::PoketchScreen s = shownScreen(true);
	(void)apps::stepPoketch(s, press(Action::Down), w);
	(void)apps::stepPoketch(s, press(Action::Right), w);
	PT_CHECK(s.button == 5);  // 5
	(void)apps::stepPoketch(s, press(Action::Confirm), w);
	PT_CHECK(s.calculator.shown == 5);
	(void)apps::stepPoketch(s, press(Action::Up), w);
	(void)apps::stepPoketch(s, press(Action::Up), w);
	PT_CHECK(s.button == 1);  // the top row stops it
	// The 7 at the panel's (7, 42), the panel's left edge at x 160 and its top at y 24.
	const input::Pointer seven{std::array<float, 2>{(160 + 12) / 256.0f, (24 + 48) / 192.0f}, true, true, false};
	apps::PoketchScreen unfocused = shownScreen(false);
	(void)apps::stepPoketch(unfocused, {}, w, seven);
	PT_CHECK(unfocused.button == 0 && unfocused.calculator.shown == 7);
	(void)apps::stepPoketch(unfocused, press(Action::Confirm), w);
	PT_CHECK(unfocused.calculator.shown == 7);  // without focus the keys go to the field
	(void)apps::stepPoketch(s, press(Action::WatchNext), w);
	PT_CHECK(s.button == 0);
}

// The analog watch at 3:00: the minute hand up, the hour hand right, nothing left of the middle.
void analogWatch() {
	const formats::Font font;
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::AnalogWatch;
	apps::PoketchText text;
	text.now.hour = 15;
	text.now.minute = 0;
	const render::Picture p = apps::poketchPicture(font, shownScreen(false), w, text);
	const auto face = pixel(p, 7, 21);
	// The dial's middle is the face's: (48, 67).
	PT_CHECK(pixel(p, 48, 67 - 20) != face && pixel(p, 48 + 12, 67) != face);
	PT_CHECK(pixel(p, 48 - 12, 67) == face && pixel(p, 48, 67 + 12) == face);
}

// The friendship checker's bands; a press shows the member's mood and asks the game for a pair of draws.
void friendshipChecker() {
	PT_CHECK(apps::moodOf(0) == 0 && apps::moodOf(1) == 1 && apps::moodOf(34) == 1 && apps::moodOf(35) == 2);
	PT_CHECK(apps::moodOf(70) == 3 && apps::moodOf(149) == 3 && apps::moodOf(150) == 4 && apps::moodOf(254) == 5);
	PT_CHECK(apps::moodOf(255) == 6);
	const formats::Font font;
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::FriendshipChecker;
	apps::PoketchText text;
	text.party = {{{}, 1, 1, false, false, 255}, {{}, 1, 1, false, false, 0}};
	apps::PoketchScreen s = shownScreen(true);
	(void)apps::stepPoketch(s, press(Action::Down), w);
	PT_CHECK((apps::stepPoketch(s, press(Action::Confirm), w) == apps::PoketchAsk{.draws = 2}) && s.mood == 1);
	const render::Picture unhappy = apps::poketchPicture(font, s, w, text);
	s.mood = 0;
	const render::Picture happy = apps::poketchPicture(font, s, w, text);
	const auto face = pixel(happy, 7, 21);
	// Mood marks from x 60, row k's at y 26 + 15 k: three for each.
	PT_CHECK(pixel(happy, 61, 27) != face && pixel(happy, 73, 27) != face && pixel(happy, 61, 42) == face);
	PT_CHECK(pixel(unhappy, 61, 42) != face && pixel(unhappy, 61, 42) != pixel(happy, 61, 27));
}

// The counter counts one a press, past 9,999 back to 0, and starts again at 0 when paged.
void counter() {
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::Counter;
	apps::PoketchScreen s = shownScreen(true);
	(void)apps::stepPoketch(s, press(Action::Confirm), w);
	(void)apps::stepPoketch(s, press(Action::Confirm), w);
	PT_CHECK(s.counter == 2);
	s.counter = apps::kCounterLimit;
	(void)apps::stepPoketch(s, press(Action::Confirm), w);
	PT_CHECK(s.counter == 0);
	s.counter = 5;
	(void)apps::stepPoketch(s, press(Action::WatchBack), w);
	PT_CHECK(s.counter == 0);
}

// The coin toss asks the game, and shows heads filled and tails as a ring.
void coinToss() {
	const formats::Font font;
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::CoinToss;
	apps::PoketchScreen s = shownScreen(true);
	PT_CHECK((apps::stepPoketch(s, press(Action::Confirm), w) == apps::PoketchAsk{.toss = true}));
	apps::tossed(s, true);
	const auto heads = pixel(apps::poketchPicture(font, s, w, {}), 48, 58);
	apps::tossed(s, false);
	const render::Picture tails = apps::poketchPicture(font, s, w, {});
	PT_CHECK(heads != pixel(tails, 48, 58) && pixel(tails, 48 - 21, 58) == heads);  // the ring's edge
}

// A font whose every letter is a solid 6 by 8 block, so that text shows in the pictures.
formats::Font blockFont() {
	formats::Font font;
	std::array<std::uint8_t, formats::Font::cell * formats::Font::cell> glyph{};
	for (int y = 4; y < 12; ++y) {
		for (int x = 0; x < 6; ++x) {
			glyph[static_cast<std::size_t>(y * formats::Font::cell + x)] = 1;
		}
	}
	font.glyphs.assign(0x200, glyph);
	font.widths.assign(0x200, 7);
	return font;
}

// The Day-Care checker: each boarder's row, and EGG only when one waits.
void dayCareChecker() {
	const formats::Font font = blockFont();
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::DayCareChecker;
	apps::PoketchText text;
	text.dayCare = {{{0x12B, 0x12C}, 10}};
	const render::Picture one = apps::poketchPicture(font, shownScreen(false), w, text);
	const auto face = pixel(one, 7, 21);
	// Rows at y 22 and 52, text 4 down; the level at x 64; the egg at y 84.
	PT_CHECK(pixel(one, 9, 27) != face && pixel(one, 65, 27) != face && pixel(one, 9, 57) == face);
	PT_CHECK(pixel(one, 9, 89) == face);
	text.dayCareEgg = true;
	PT_CHECK(pixel(apps::poketchPicture(font, shownScreen(false), w, text), 9, 89) != face);
}

// The history: a name in its record's place, none for an empty record or a number past the names.
void pokemonHistory() {
	const formats::Font font = blockFont();
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::PokemonHistory;
	w.history[0].species = 1;
	w.history[7].species = 2;  // the second column's second row
	w.history[3].species = 999;
	apps::PoketchText text;
	text.speciesNames = {{}, {0x12B}, {0x12C}};
	const render::Picture p = apps::poketchPicture(font, shownScreen(false), w, text);
	const auto face = pixel(p, 7, 21);
	// Columns at x 8 and 50, rows from y 20 15 apart, text 4 down.
	PT_CHECK(pixel(p, 9, 25) != face && pixel(p, 51, 40) != face && pixel(p, 51, 25) == face && pixel(p, 9, 70) == face);
	// The link searcher says it finds no one, at the face's middle (y 59, text 4 down), not where "not there yet" is.
	w.shown = script::watch::App::LinkSearcher;
	const render::Picture link = apps::poketchPicture(font, shownScreen(false), w, text);
	PT_CHECK(pixel(link, 11, 64) != face && pixel(link, 11, 29) == face);
}

// The calendar for 19 December 2026, a Saturday: the 1st is a Tuesday, cell 2; a press asks to mark that cell's day.
void calendar() {
	sim::clock::Moment now;
	now.year = 26;
	now.month = 12;
	now.day = 19;
	now.weekday = 6;
	PT_CHECK(apps::firstWeekday(now) == 2 && apps::daysIn(now) == 31);
	sim::clock::Moment february = now;
	february.month = 2;
	february.year = 28;
	PT_CHECK(apps::daysIn(february) == 29);
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::Calendar;
	apps::PoketchScreen s = shownScreen(true);
	s.button = 1;
	PT_CHECK(apps::stepPoketch(s, press(Action::Confirm), w, {}, now) == apps::PoketchAsk{});  // before the 1st
	PT_CHECK((apps::stepPoketch(s, press(Action::Right), w, {}, now) == apps::PoketchAsk{}) && s.button == 2);
	PT_CHECK((apps::stepPoketch(s, press(Action::Confirm), w, {}, now) == apps::PoketchAsk{.markDay = 1}));
	// The 1st marked fills its cell, at (7 + 2 x 12, 24); a mark of another month does not.
	const formats::Font font;
	apps::PoketchText text;
	text.now = now;
	s.focused = false;
	w.days = 1;
	w.month = 11;
	const auto other = pixel(apps::poketchPicture(font, s, w, text), 33, 33);
	w.month = 12;
	PT_CHECK(pixel(apps::poketchPicture(font, s, w, text), 33, 33) != other);
}

// The roulette speeds up to its top speed; the stop asks for a draw, whose low bits hold it; then it brakes to rest.
void roulette() {
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::Roulette;
	apps::PoketchScreen s = shownScreen(true);
	(void)apps::stepPoketch(s, press(Action::Confirm), w);
	(void)apps::stepPoketch(s, {}, w);  // it turns from the step after the press
	PT_CHECK(s.roulette.phase == apps::Roulette::Phase::Spinning && s.roulette.speed == apps::kRouletteSpeedUp);
	for (int k = 0; k < 60; ++k) {
		(void)apps::stepPoketch(s, {}, w);
	}
	PT_CHECK(s.roulette.speed == apps::kRouletteTopSpeed);
	PT_CHECK((apps::stepPoketch(s, press(Action::Confirm), w) == apps::PoketchAsk{.stopSpin = true}));
	apps::stopped(s, 0xFB);  // a delay of 3
	int steps = 0;
	while (s.roulette.phase != apps::Roulette::Phase::Resting && steps < 1000) {
		(void)apps::stepPoketch(s, {}, w);
		++steps;
	}
	// 4 steps held at the stop speed (the 4th turns to braking), then 0x1A00 / 0x50 = 83.2, so 84 braking.
	PT_CHECK(steps == 4 + 84 && s.roulette.speed == 0);
	const std::uint32_t rest = s.roulette.angle;
	(void)apps::stepPoketch(s, {}, w);
	PT_CHECK(s.roulette.angle == rest);
}

// The kitchen timer: each digit wraps alone; GO at 00:00 does nothing; it counts 60 steps a second and rings at 0.
void kitchenTimer() {
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::KitchenTimer;
	apps::PoketchScreen s = shownScreen(true);
	const auto pressButton = [&](std::uint8_t button) {
		s.button = button;
		(void)apps::stepPoketch(s, press(Action::Confirm), w);
	};
	pressButton(8);
	PT_CHECK(!s.timer.running);  // 00:00
	pressButton(6);              // the seconds' tens down: 0 to 5
	pressButton(2);              // and up: 5 to 0
	pressButton(2);
	pressButton(7);              // the seconds' ones down: 0 to 9
	PT_CHECK((s.timer.digits == std::array<std::uint8_t, 4>{0, 0, 1, 9}));
	pressButton(8);
	PT_CHECK(s.timer.running && s.timer.left == 19 * apps::kStepsPerSecond);  // it counts from the next step
	for (std::uint32_t k = 0; k < 19 * apps::kStepsPerSecond; ++k) {
		(void)apps::stepPoketch(s, {}, w);
	}
	PT_CHECK(!s.timer.running && s.timer.rang && s.timer.left == 0);
	pressButton(0);
	PT_CHECK(!s.timer.rang && s.timer.digits[0] == 1);
}

// The dot artist: a click asks for that dot's next shade; held, each dot once as the pen comes onto it; the shades.
void dotArtist() {
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::DotArtist;
	apps::PoketchScreen s = shownScreen(false);
	// Dot n at the panel's (12 + 3 (n mod 24), 26 + 3 (n / 24)); the panel from DS (160, 24).
	const auto at = [](int x, int y, bool clicked, bool held) {
		return input::Pointer{std::array<float, 2>{(160.5f + static_cast<float>(x)) / 256.0f, (24.5f + static_cast<float>(y)) / 192.0f}, true, clicked, held};
	};
	PT_CHECK((apps::stepPoketch(s, {}, w, at(12, 26, true, true)) == apps::PoketchAsk{.dot = 1}));
	PT_CHECK((apps::stepPoketch(s, {}, w, at(13, 27, false, true)) == apps::PoketchAsk{}));  // the same dot, held
	PT_CHECK((apps::stepPoketch(s, {}, w, at(15, 26, false, true)) == apps::PoketchAsk{.dot = 2}));
	PT_CHECK((apps::stepPoketch(s, {}, w, at(15, 26, true, true)) == apps::PoketchAsk{.dot = 2}));  // a fresh press
	(void)apps::stepPoketch(s, {}, w, at(15, 26, false, false));
	PT_CHECK(!s.lastDot);
	const formats::Font font;
	w.dots[0] = 0b1100'0000;  // dot 3 darkest
	const render::Picture p = apps::poketchPicture(font, s, w, {});
	PT_CHECK(pixel(p, 12 + 9, 26) != pixel(p, 12, 26) && pixel(p, 12 + 3, 26) == pixel(p, 12, 26));
}

// The move tester's sum on a synthetic chart, and its arrows stepping through the list, the second type through none.
void moveTester() {
	std::vector<std::int8_t> chart(std::size_t{apps::kTypes} * apps::kTypes, 0);
	const auto set = [&](int move, int target, std::int8_t v) { chart[static_cast<std::size_t>(move * apps::kTypes + target)] = v; };
	set(1, 2, 1);                // super effective
	set(1, 3, -1);               // not very
	set(1, 4, apps::kImmune);
	PT_CHECK(apps::effectiveness(chart, 1, 0, apps::kNoType) == 3);
	PT_CHECK(apps::effectiveness(chart, 1, 2, apps::kNoType) == 4 && apps::effectiveness(chart, 1, 2, 2) == 4);
	PT_CHECK(apps::effectiveness(chart, 1, 2, 3) == 3 && apps::effectiveness(chart, 1, 3, 3) == 2);
	set(1, 5, 1);
	PT_CHECK(apps::effectiveness(chart, 1, 2, 5) == 5 && apps::effectiveness(chart, 1, 2, 4) == 0);
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::MoveTester;
	apps::PoketchScreen s = shownScreen(true);
	(void)apps::stepPoketch(s, press(Action::Confirm), w);  // the move's type back: 0 to 17
	PT_CHECK(s.tester.at[0] == apps::kTypes - 1);
	s.button = 5;
	(void)apps::stepPoketch(s, press(Action::Confirm), w);
	PT_CHECK(s.tester.at[2] == 1);
	s.button = 4;
	(void)apps::stepPoketch(s, press(Action::Confirm), w);
	(void)apps::stepPoketch(s, press(Action::Confirm), w);
	PT_CHECK(s.tester.at[2] == apps::kTypes);  // none, the list's last
}

// The trainer counter shows the chain; the matchup checker fills its two places and shows the rule's percentage.
void counters() {
	const formats::Font font = blockFont();
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::TrainerCounter;
	apps::PoketchText text;
	text.chain = 40;
	text.speciesNames = {{}, {0x12B}};
	text.bestChains = {{{1, 40}, {}, {}}};
	const render::Picture p = apps::poketchPicture(font, shownScreen(false), w, text);
	const auto face = pixel(p, 7, 21);
	// The digits 0040 from x 14 at y 26: the first two show 0 (an upper left stroke), the best chain's row at y 62.
	PT_CHECK(pixel(p, 14, 26 + 5) != face && pixel(p, 9, 67) != face && pixel(p, 65, 67) != face && pixel(p, 9, 82) == face);

	w.shown = script::watch::App::MatchupChecker;
	text.party = {{{0x12B}, 1, 1, false, false, 0}, {{0x12C}, 1, 1, false, false, 0}};
	text.matchups = {{0, 3}, {3, 0}};
	apps::PoketchScreen s = shownScreen(true);
	(void)apps::stepPoketch(s, press(Action::Confirm), w);
	(void)apps::stepPoketch(s, press(Action::Confirm), w);  // the same member again: still one place
	PT_CHECK(s.pair[0] == 0 && !s.pair[1]);
	(void)apps::stepPoketch(s, press(Action::Down), w);
	(void)apps::stepPoketch(s, press(Action::Confirm), w);
	PT_CHECK(s.pair[0] == 0 && s.pair[1] == 1);
	PT_CHECK(pixel(apps::poketchPicture(font, s, w, text), 11, 111) != face);  // 70%
	(void)apps::stepPoketch(s, press(Action::Confirm), w);
	PT_CHECK(s.pair[0] == 1 && !s.pair[1]);
}

// The dowsing machine marks the items within reach of the touched tile, by each item's size; the berry searcher draws
// the ripe plots' points.
void finders() {
	const formats::Font font = blockFont();
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::DowsingMachine;
	apps::PoketchText text;
	// Reach 8 pixels: only the tile itself; 24: a diagonal neighbour (15.6 pixels); 48 but far off.
	text.hiddenItems = {{2, 0, 0}, {3, 1, 1}, {-5, 5, 2}, {4, 0, 0}};
	apps::PoketchScreen s = shownScreen(true);
	// The grid: 15 by 14 tiles of 5 pixels from (10, 28); the player's tile x 7 and row 7.
	const auto tileAt = [](int dx, int dz, int ox = 2, int oy = 2) {
		return std::array<int, 2>{10 + (dx + 7) * 5 + ox, 28 + (dz + 7) * 5 + oy};
	};
	s.button = static_cast<std::uint8_t>(7 * 15 + 9);  // the tile 2 east of the player
	(void)apps::stepPoketch(s, press(Action::Confirm), w);
	PT_CHECK(s.dowsed == 7 * 15 + 9);
	s.focused = false;
	const render::Picture p = apps::poketchPicture(font, s, w, text);
	const auto at = [&](std::array<int, 2> xy) {
		return pixel(p, static_cast<std::size_t>(xy[0]), static_cast<std::size_t>(xy[1]));
	};
	const auto mark = at(tileAt(2, 0, 0, 0));
	PT_CHECK(at(tileAt(3, 1, 0, 0)) == mark && at(tileAt(-5, 5, 0, 0)) != mark && at(tileAt(4, 0, 0, 0)) != mark);
	PT_CHECK(at(tileAt(1, 0, 0, 0)) != mark);

	w.shown = script::watch::App::BerrySearcher;
	text.ripePlots = {{128, 96}, {128, 96}};
	text.playerPoint = std::array<std::uint8_t, 2>{0, 0};
	const render::Picture b = apps::poketchPicture(font, shownScreen(false), w, text);
	// (128, 96) of 256 by 192 is the face's middle: (6 + 42, 20 + 47).
	PT_CHECK(pixel(b, 48, 67) != pixel(b, 30, 40) && pixel(b, 6, 20) != pixel(b, 30, 40));
}

// The color changer: a press asks for that colour; each swatch shows its set's colours 1-4; the kept one is framed.
void colorChanger() {
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::ColorChanger;
	w.colour = 2;
	apps::PoketchScreen s = shownScreen(true);
	s.button = 5;
	PT_CHECK((apps::stepPoketch(s, press(Action::Confirm), w) == apps::PoketchAsk{.colour = 6}));
	apps::PoketchArt art;
	art.colorSets[2][1] = 0x001F;
	art.colorSets[2][2] = 0x7C00;
	apps::PoketchText text;
	text.art = &art;
	const render::Picture p = apps::poketchPicture(blockFont(), shownScreen(false), w, text);
	// Swatch 2 at (50, 44), 16 square in quarters of 8; its frame from (48, 42).
	PT_CHECK(pixel(p, 50, 44) != pixel(p, 58, 44) && pixel(p, 58, 44) != pixel(p, 50, 52));
	PT_CHECK(pixel(p, 48, 42) != pixel(p, 8, 22) && pixel(p, 8, 42) == pixel(p, 8, 22));
}

// The marking map: the keys pick a mark up, move it and drop it; the mouse carries one and lets it go; each drop asks
// the game to keep the place, in DS screen pixels.
void markingMap() {
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::MarkingMap;
	apps::PoketchScreen s = shownScreen(true);
	(void)apps::stepPoketch(s, press(Action::Confirm), w);  // mark 0, at (104, 152)
	(void)apps::stepPoketch(s, press(Action::Right), w);
	PT_CHECK((apps::stepPoketch(s, press(Action::Confirm), w) ==
			  apps::PoketchAsk{.mark = 1, .markAt = std::array<std::uint8_t, 2>{110, 152}}));
	PT_CHECK(!s.markHeld);
	// The map from face (6, 35) at a third of the DS's size: mark 1 at (120, 152) is at face (46, 85).
	const auto at = [](int x, int y, bool clicked, bool held) {
		return input::Pointer{std::array<float, 2>{(160.5f + static_cast<float>(x)) / 256.0f,
												   (24.5f + static_cast<float>(y)) / 192.0f},
							  true, clicked, held};
	};
	s.focused = false;
	PT_CHECK((apps::stepPoketch(s, {}, w, at(46, 85, true, true)) == apps::PoketchAsk{}) && s.markHeld == 1);
	(void)apps::stepPoketch(s, {}, w, at(50, 85, false, true));
	PT_CHECK((apps::stepPoketch(s, {}, w, at(50, 85, false, false)) ==
			  apps::PoketchAsk{.mark = 2, .markAt = std::array<std::uint8_t, 2>{132, 150}}));
	const render::Picture p = apps::poketchPicture(blockFont(), s, w, {});
	PT_CHECK(pixel(p, 40, 85) != pixel(p, 30, 70) && pixel(p, 30, 70) != pixel(p, 8, 22));
}

// The field's things on the marking map: the player's block, by the places' columns and rows, and a fixed marker
// shown; none without the places, and a marker not shown is not drawn.
void markingMapPlaces() {
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::MarkingMap;
	apps::MapPlaces places;
	for (std::size_t k = 0; k < apps::kBlockColumns; ++k) {
		places.columns[k] = static_cast<std::uint16_t>(30 + 6 * k);
	}
	for (std::size_t k = 0; k < apps::kBlockRows; ++k) {
		places.rows[k] = static_cast<std::uint16_t>(6 * k);
	}
	places.markers[0] = {150, 30};
	places.markers[1] = {210, 90};
	apps::PoketchText text;
	const render::Picture bare = apps::poketchPicture(blockFont(), shownScreen(false), w, text);
	text.places = &places;
	text.playerBlock = std::array<std::int32_t, 2>{5, 10};  // DS (60, 60): face (6 + 20, 35 + 20)
	text.markers[0] = true;                                  // DS (150, 30): face (56, 45)
	const render::Picture p = apps::poketchPicture(blockFont(), shownScreen(false), w, text);
	PT_CHECK(pixel(p, 26, 55) != pixel(bare, 26, 55) && pixel(p, 56, 45) != pixel(bare, 56, 45));
	PT_CHECK(pixel(p, 76, 65) == pixel(bare, 76, 65));  // marker 1, not shown
	text.playerBlock = std::array<std::int32_t, 2>{40, 10};  // past the columns: not drawn
	PT_CHECK(pixel(apps::poketchPicture(blockFont(), shownScreen(false), w, text), 26, 55) == pixel(bare, 26, 55));
}

// The memo pad: the keys move the pen and draw, Down past the bottom goes back to the buttons; the mouse draws while
// held; the eraser and CLEAR.
void memoPad() {
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::MemoPad;
	apps::PoketchScreen s = shownScreen(true);
	const auto step = [&](Action a) { (void)apps::stepPoketch(s, press(a), w); };
	step(Action::Up);
	step(Action::Confirm);
	step(Action::Right);
	step(Action::Confirm);
	PT_CHECK(s.memo.onDrawing && s.memo.dot(20, 16) && s.memo.dot(21, 16) && s.memo.dots.count() == 2);
	for (int k = 0; k < 16; ++k) {
		step(Action::Down);
	}
	PT_CHECK(!s.memo.onDrawing && s.memo.penY == 31);
	step(Action::Right);
	step(Action::Confirm);
	PT_CHECK(s.memo.eraser);
	// The mouse held over the drawing's first dot, at the panel's (8, 22): DS (168, 46). Unfocused, it still draws.
	s.focused = false;
	const input::Pointer first{std::array<float, 2>{168.5f / 256.0f, 46.5f / 192.0f}, false, false, true};
	s.memo.eraser = false;
	(void)apps::stepPoketch(s, {}, w, first);
	PT_CHECK(s.memo.dot(0, 0));
	s.memo.eraser = true;
	(void)apps::stepPoketch(s, {}, w, first);
	PT_CHECK(!s.memo.dot(0, 0));
	s.focused = true;
	s.button = 2;
	step(Action::Confirm);
	PT_CHECK(s.memo.dots.none());
}

// The pedometer shows the steps and its button asks for 0.
void pedometer() {
	const formats::Font font;
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::Pedometer;
	w.steps = 12345;
	apps::PoketchScreen s = shownScreen(true);
	PT_CHECK((apps::stepPoketch(s, press(Action::Confirm), w) == apps::PoketchAsk{.resetSteps = true}));
	// Five digits 78 wide from x 9, at y 44: the first, 1, has its upper right stroke and not its top.
	const render::Picture p = apps::poketchPicture(font, s, w, {});
	const auto face = pixel(p, 7, 21);
	PT_CHECK(pixel(p, 9 + 13, 44 + 5) != face && pixel(p, 9 + 7, 44 + 1) == face);
}

// The Pokémon list's HP bars: three colours by what is left; an egg has none.
void pokemonList() {
	const formats::Font font;
	script::watch::Watch w;
	w.given = true;
	w.shown = script::watch::App::PokemonList;
	apps::PoketchText text;
	text.party = {{{}, 40, 40, false, false}, {{}, 10, 40, true, false}, {{}, 5, 40, false, false}, {{}, 0, 0, false, true}};
	const render::Picture p = apps::poketchPicture(font, shownScreen(false), w, text);
	const auto face = pixel(p, 7, 21);
	// Row k's bar from (50, 28 + 15 k).
	const auto high = pixel(p, 51, 29), mid = pixel(p, 51, 44), low = pixel(p, 51, 59);
	PT_CHECK(high != mid && mid != low && high != low && high != face);
	PT_CHECK(pixel(p, 51, 74) == face);              // the egg
	PT_CHECK(pixel(p, 50 + 33, 44) != face);         // the held item's mark
	PT_CHECK(pixel(p, 50 + 33, 29) == face);
	PT_CHECK(pixel(p, 50 + 20, 44) != mid);          // a quarter left: the bar is not full
}

}  // namespace

int main() {
	showing();
	digitalWatch();
	keptColours();
	givenFade();
	calculator();
	buttons();
	memoPad();
	calendar();
	roulette();
	kitchenTimer();
	dotArtist();
	moveTester();
	counters();
	finders();
	colorChanger();
	markingMap();
	markingMapPlaces();
	dayCareChecker();
	pokemonHistory();
	friendshipChecker();
	counter();
	coinToss();
	analogWatch();
	pedometer();
	pokemonList();
	return test::finish("poketch_screen_test");
}
