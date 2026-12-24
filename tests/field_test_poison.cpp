// Poison in the field (field-movement.md, Poison): synthetic parties, as tools/harness/field_poison.py checks them
// against the game.
#include <cstdio>
#include <vector>

#include "rom_fixture.h"
#include "sim/battle/constants.h"
#include "sim/field_poison.h"

using namespace pt;
using test::failures;

namespace {

namespace poison = sim::poison;
using sim::battle::Battler;

Battler member(std::uint32_t status, std::uint16_t hp, std::uint8_t friendship = 70) {
	Battler b;
	b.species = 387;
	b.status = status;
	b.hp = hp;
	b.maxHp = 40;
	b.friendship = friendship;
	return b;
}

// Checks a and b: 1 HP on every 4th step, poison or bad poison, and nothing else changes.
void hurts() {
	for (const std::uint32_t status : {sim::battle::kPoisoned, sim::battle::kBadlyPoisoned}) {
		std::vector<Battler> party{member(status, 20)};
		std::uint16_t count = 0;
		std::vector<int> fell;
		for (int step = 1; step <= 12; ++step) {
			const std::uint16_t before = party[0].hp;
			const auto hurt = poison::step(party, count);
			if (party[0].hp < before) {
				fell.push_back(step);
				PT_CHECK(hurt == poison::Hurt::Shake);
			} else {
				PT_CHECK(hurt == poison::Hurt::None);
			}
		}
		PT_CHECK((fell == std::vector<int>{4, 8, 12}) && party[0].hp == 17 && party[0].status == status &&
				 party[0].friendship == 70 && count == 0);
	}
}

// Checks c and d: at 1 HP (reached now, or there before) the member stays at 1 and loses friendship by its band; the
// cure clears its whole status.
void ends() {
	std::vector<Battler> party{member(sim::battle::kPoisoned, 2, 100), member(sim::battle::kPoisoned, 2, 200),
							   member(sim::battle::kBadlyPoisoned | 0x300, 1, 3)};
	std::uint16_t count = poison::kStride - 1;
	PT_CHECK(poison::step(party, count) == poison::Hurt::AtEnd);
	PT_CHECK(party[0].hp == 1 && party[1].hp == 1 && party[2].hp == 1);
	PT_CHECK(party[0].friendship == 95 && party[1].friendship == 190 && party[2].friendship == 0);
	PT_CHECK((poison::ends(party) == std::vector<std::uint8_t>{1, 1, 1}));
	PT_CHECK(poison::cure(party[2]) && party[2].status == 0 && !poison::cure(party[2]));
	PT_CHECK((poison::ends(party) == std::vector<std::uint8_t>{1, 1, 0}));
}

// Check f: an egg, a fainted member and one with no poison are untouched; a burn is no poison for the cure.
void skips() {
	Battler egg = member(sim::battle::kPoisoned, 20);
	egg.egg = true;
	std::vector<Battler> party{member(sim::battle::kPoisoned, 0), egg, member(sim::battle::kBurned, 20),
							   member(0, 1)};
	const std::vector<Battler> before = party;
	std::uint16_t count = poison::kStride - 1;
	PT_CHECK(poison::step(party, count) == poison::Hurt::None);
	for (std::size_t i = 0; i < party.size(); ++i) {
		PT_CHECK(party[i].hp == before[i].hp && party[i].status == before[i].status &&
				 party[i].friendship == before[i].friendship);
	}
	PT_CHECK(!poison::cure(party[2]) && !poison::cure(party[3]) && party[2].status == sim::battle::kBurned);
}

}  // namespace

int main() {
	hurts();
	ends();
	skips();
	return test::finish("field_poison_test");
}
