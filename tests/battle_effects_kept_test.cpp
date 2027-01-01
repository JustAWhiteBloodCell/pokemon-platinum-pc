// SolarBeam's damage in the weathers that weaken it (docs/re/battle-moves-3.md, SolarBeam).

#include "battle_effects_test.h"
#include "battle_fixture.h"
#include "rom_fixture.h"

using namespace pt;
using namespace pt::test::battle;

namespace {

// SolarBeam's damage before the 2 is halved in rain, sand and hail, and not in sun.
void weakBeam() {
	const Data d = data();
	const Move &beam = d.moves[76];
	const auto in = [&](Weather w) {
		return damage(measured(), measured(), beam, d.types, false, 100, false, Screened::None, w).value_or(0);
	};
	const int clear = in(Weather::None);
	PT_CHECK(clear > 2 && in(Weather::Sun) == clear);
	for (const Weather w : {Weather::Rain, Weather::Sand, Weather::Hail}) {
		PT_CHECK(in(w) == (clear - 2) / 2 + 2);
	}
}

}  // namespace

void keptOffAndKindled() {
	weakBeam();
}
