// Egg cycles and the hatch (field-movement.md, Egg cycles; script-commands/400-499.md, Command 428): synthetic
// parties, as tools/harness/field_eggs.py checks them against the game.
#include <cstdio>
#include <vector>

#include "rom_fixture.h"
#include "sim/eggs.h"

using namespace pt;
using test::failures;

namespace {

namespace eggs = sim::eggs;
using sim::battle::Battler;

Battler egg(std::uint8_t counter) {
	Battler b;
	b.species = 387;
	b.egg = true;
	b.friendship = counter;
	return b;
}

// The harness's first case: the count at 250 and the counter 3; the fifth step makes the cycle.
void cycles() {
	std::vector<Battler> party{egg(3)};
	std::uint8_t steps = 250;
	for (int i = 0; i < 4; ++i) {
		PT_CHECK(!eggs::step(party, steps));
	}
	PT_CHECK(party[0].friendship == 3 && steps == 254);
	PT_CHECK(!eggs::step(party, steps));
	PT_CHECK(party[0].friendship == 2 && steps == 0);
	PT_CHECK(!eggs::step(party, steps) && steps == 1);
	// A full cycle more: 255 steps.
	for (int i = 0; i < eggs::kCycleSteps - 2; ++i) {
		PT_CHECK(!eggs::step(party, steps));
	}
	PT_CHECK(party[0].friendship == 2);
	PT_CHECK(!eggs::step(party, steps) && party[0].friendship == 1);
}

// The second: the counter 0 starts the hatch on the cycle and stays 0; an egg after it is not counted.
void readies() {
	std::vector<Battler> party{Battler{}, egg(0), egg(5)};
	party[0].species = 25;
	PT_CHECK(eggs::ready(party) == std::optional<std::size_t>{1});
	std::uint8_t steps = 254;
	PT_CHECK(eggs::step(party, steps));
	PT_CHECK(party[1].friendship == 0 && party[2].friendship == 5 && steps == 0);
	party[1].egg = false;
	PT_CHECK(!eggs::ready(party));
}

// An egg before one at 0 still loses its cycle; a hastening member takes 2, never below 0.
void hastens() {
	std::vector<Battler> party{egg(4), egg(1), egg(0)};
	std::uint8_t steps = 254;
	PT_CHECK(eggs::step(party, steps));
	PT_CHECK(party[0].friendship == 3 && party[1].friendship == 0);
	Battler warm;
	warm.species = 126;
	warm.ability = eggs::kHasteners[1];
	party = {warm, egg(4), egg(1)};
	steps = 254;
	PT_CHECK(!eggs::step(party, steps));
	PT_CHECK(party[1].friendship == 2 && party[2].friendship == 0);
}

void hatches() {
	Battler b = egg(0);
	b.nickname[0] = 1;
	sim::wild::DexBits caught{}, seen{};
	eggs::hatch(b, caught, seen);
	PT_CHECK(!b.egg && b.friendship == eggs::kHatchedFriendship && b.nickname == decltype(b.nickname){});
	// Species 387: bit 2 of byte 48, as the game sets them.
	PT_CHECK(caught[48] == 4 && seen[48] == 4);
}

}  // namespace

int main() {
	cycles();
	readies();
	hastens();
	hatches();
	return test::finish("eggs_test");
}
