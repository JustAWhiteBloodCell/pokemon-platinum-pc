// The Pokétch's state (docs/design/poketch.md, The simulation): adding apps, paging and the pedometer, synthetic.
#include <cstdio>
#include <vector>

#include "rom_fixture.h"
#include "sim/watch.h"

using namespace pt;
using test::failures;

namespace {

namespace watch = sim::watch;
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

int main() {
	newGame();
	paging();
	pedometer();
	return test::finish("watch_test");
}
