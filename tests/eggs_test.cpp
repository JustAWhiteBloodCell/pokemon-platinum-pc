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

// Friendship by walking, as tools/harness/field_friendship.py checks it: a draw a member on the 128th step.
void befriends() {
	sim::wild::State s;
	Battler fainted, luxury, full;
	fainted.friendship = 99;
	fainted.maxHp = 20;
	luxury.friendship = 100;
	constexpr std::uint16_t kLuxuryBall = 11, kBell = 1;
	luxury.ball = kLuxuryBall;
	full.friendship = 254;
	Battler both = luxury;
	both.item = kBell;
	const std::vector<std::array<std::uint8_t, 2>> holds{{0, 0}, {eggs::kSootheBell, 0}};
	bool rose = false, stayed = false;
	for (std::uint32_t seed = 0; seed < 32; ++seed) {
		s.party = {egg(20), fainted, luxury, both, full};
		s.field.state = seed;
		s.friendshipSteps = eggs::kFriendshipSteps - 2;
		eggs::befriend(s, 0, holds);
		PT_CHECK(s.friendshipSteps == eggs::kFriendshipSteps - 1 && s.field.state == seed);
		eggs::befriend(s, 0, holds);
		sim::Lcg r{seed};
		const std::vector<int> before{20, 99, 100, 100, 254}, step{0, 1, 2, 3, 1};
		for (std::size_t i = 0; i < s.party.size(); ++i) {
			const bool even = r.next() % 2 == 0;
			PT_CHECK(s.party[i].friendship == before[i] + (even ? step[i] : 0));
			(even ? rose : stayed) = true;
		}
		PT_CHECK(s.friendshipSteps == 0 && s.field.state == r.state);
	}
	PT_CHECK(rose && stayed);
}

}  // namespace

int main() {
	cycles();
	readies();
	hastens();
	hatches();
	befriends();
	return test::finish("eggs_test");
}
