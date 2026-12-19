// The Pokétch's state (docs/design/poketch.md, The simulation): adding apps, paging and the pedometer, synthetic.
#include <cstdio>
#include <vector>

#include "rom_fixture.h"
#include "script/watch.h"

using namespace pt;
using test::failures;

namespace {

namespace watch = script::watch;
using watch::App;

// A new game holds the digital watch alone, on screen, and the marks in their row.
void newGame() {
	const watch::Watch w;
	PT_CHECK(watch::holds(w, App::DigitalWatch) && !watch::holds(w, App::Calculator) && w.shown == App::DigitalWatch);
	PT_CHECK(w.marks[0] == (std::array<std::uint8_t, 2>{104, 152}) && w.marks[5] == (std::array<std::uint8_t, 2>{184, 152}));
}

// Jubilife's apps, 0, 1, 3 and 4: next goes 0, 1, 3, 4, 0 and previous the other way; one app stays put.
void paging() {
	watch::Watch alone;
	watch::page(alone, true);
	PT_CHECK(alone.shown == App::DigitalWatch);
	watch::Watch w;
	for (const App app : {App::Calculator, App::Pedometer, App::PokemonList}) {
		watch::add(w, app);
	}
	std::vector<App> seen;
	for (int k = 0; k < 4; ++k) {
		watch::page(w, true);
		seen.push_back(w.shown);
	}
	PT_CHECK(seen == (std::vector<App>{App::Calculator, App::Pedometer, App::PokemonList, App::DigitalWatch}));
	watch::page(w, false);
	PT_CHECK(w.shown == App::PokemonList);
	watch::add(w, App::AlarmClock);
	watch::page(w, true);
	watch::page(w, true);
	PT_CHECK(w.shown == App::DigitalWatch);  // through the last app and round
	watch::page(w, false);
	PT_CHECK(w.shown == App::AlarmClock);
}

// The pedometer counts once given and added, and goes back to 0 past 99,999.
void pedometer() {
	watch::Watch w;
	watch::add(w, App::Pedometer);
	watch::countStep(w);
	PT_CHECK(w.steps == 0);  // not given yet
	w.given = true;
	watch::countStep(w);
	PT_CHECK(w.steps == 1 && w.counting);
	w.steps = watch::kPedometerWrap - 1;
	watch::countStep(w);
	PT_CHECK(w.steps == 0);
	watch::Watch without;
	without.given = true;
	watch::countStep(without);
	PT_CHECK(without.steps == 0);
	watch::add(w, App::Pedometer);
	PT_CHECK(watch::holds(w, App::Pedometer) && w.apps == 0b1001u);  // twice is once
}

}  // namespace

// Section 5: a round trip keeps every field and the bytes it does not know; zeros read as a new game; each kind of
// byte the game never writes is refused, and a short section.
void section() {
	watch::Watch w;
	w.given = w.counting = w.picture = true;
	w.colour = 5;
	watch::add(w, App::Calculator);
	watch::add(w, App::AlarmClock);
	w.shown = App::AlarmClock;
	w.steps = 99'999;
	w.alarm = 0x0ABC;
	w.dots[0] = 0x1B;
	w.dots[119] = 0xE4;
	w.days = 0x8000'0001;
	w.month = 12;
	w.marks[5] = {7, 9};
	w.history[11] = {493, 0x1234, 0xFF};
	std::array<std::uint8_t, watch::kSectionBytes> b{};
	b[0x22] = 0x5A;  // a byte between the apps and the steps
	b[0xB6] = 0xA5;  // and one between the marks and the history
	watch::writeSection(w, b);
	PT_CHECK(b[0] == (1 | 2 | 4 | 5 << 3) && b[1] == 3 && b[2] == 24 && b[3] == 1 && b[4] == 1 && b[5] == 0 && b[27] == 1);
	PT_CHECK(b[0x24] == 0x9F && b[0x25] == 0x86 && b[0x26] == 0x01 && b[0x2A] == 0x1B && b[0xA8] == 12 && b[0xB3] == 7);
	PT_CHECK(b[0x22] == 0x5A && b[0xB6] == 0xA5 && b[0x110] == 0xED && b[0x111] == 0x01);
	const auto back = watch::readSection(b);
	PT_CHECK(back.has_value() && *back == w);

	const std::array<std::uint8_t, watch::kSectionBytes> zeros{};
	PT_CHECK(watch::readSection(zeros) == watch::Watch{});
	PT_CHECK(!watch::readSection(std::span(b).first(watch::kSectionBytes - 1)));
	const std::vector<std::pair<std::size_t, std::uint8_t>> bad{
		{0, 0x40},   // a flag past bit 5
		{4, 2},      // an app byte past 1
		{2, 25},     // the app shown past 24
		{2, 2},      // the app shown not held
		{0x26, 2},   // steps past 99,999
		{0x117, 1},  // a history form past 0xFF
	};
	for (const auto &[at, v] : bad) {
		auto c = b;
		c[at] = v;
		PT_CHECK(!watch::readSection(c));
	}
}

// The panel's changes: paging, the pedometer's reset, a day marked and unmarked, a month's marks cleared, a dot's
// shade going round.
void changes() {
	watch::Watch w;
	watch::add(w, App::Pedometer);
	w.steps = 50;
	watch::apply(w, {.page = true, .next = true, .resetSteps = true}, 1);
	PT_CHECK(w.shown == App::Pedometer && w.steps == 0);
	watch::apply(w, {.markDay = 31}, 3);
	watch::apply(w, {.markDay = 2}, 3);
	PT_CHECK(w.month == 3 && w.days == (1u << 30 | 1u << 1));
	watch::apply(w, {.markDay = 2}, 3);
	PT_CHECK(w.days == 1u << 30);
	watch::apply(w, {.markDay = 5}, 4);
	PT_CHECK(w.month == 4 && w.days == 1u << 4);
	watch::apply(w, {.markDay = 32}, 4);
	PT_CHECK(w.days == 1u << 4);
	for (int k = 0; k < 3; ++k) {
		watch::apply(w, {.dot = 6}, 4);  // dot 5: byte 1, bits 2-3
	}
	PT_CHECK(w.picture && w.dots[1] == 3 << 2);
	watch::apply(w, {.dot = 6}, 4);
	PT_CHECK(w.dots[1] == 0);
	watch::apply(w, {.dot = 481}, 4);  // past the picture: nothing
	PT_CHECK(w.dots[1] == 0);
	watch::apply(w, {.colour = 8}, 4);
	PT_CHECK(w.colour == 7);
	watch::apply(w, {.colour = 9}, 4);  // past the eight: nothing
	PT_CHECK(w.colour == 7);
	watch::apply(w, {.mark = 6, .markAt = {12, 34}}, 4);
	watch::apply(w, {.mark = 7, .markAt = {1, 1}}, 4);  // past the six: nothing
	PT_CHECK((w.marks[5] == std::array<std::uint8_t, 2>{12, 34}) && w.marks[0] == watch::Watch::newGameMarks()[0]);
}

int main() {
	changes();
	newGame();
	paging();
	pedometer();
	section();
	return test::finish("watch_test");
}
