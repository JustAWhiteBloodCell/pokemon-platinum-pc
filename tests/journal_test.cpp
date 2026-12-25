// What play writes in the journal (docs/re/saves.md, The journal): a new day's page, the list's repeats and order, and
// the lines of the last Pokémon and trainer.

#include <initializer_list>
#include <utility>

#include "rom_fixture.h"
#include "script/journal.h"

using namespace pt;
using formats::JournalDeed;
using formats::JournalPage;
using script::journal::Kind;

namespace {

JournalDeed deed(Kind kind, std::uint16_t value = 0, std::uint16_t second = 0) {
	return {.kind = std::to_underlying(kind), .second = second, .value = value};
}

bool holds(const JournalPage &page, std::initializer_list<JournalDeed> deeds) {
	std::array<JournalDeed, formats::journalDeeds> want{};
	std::ranges::copy(deeds, want.begin());
	return page.deeds == want;
}

void pages() {
	formats::Journal j{};
	const script::journal::Day first{26, 12, 4, 24}, next{26, 12, 5, 25};
	PT_CHECK(script::journal::open(j, first, 411) && j[0].zone == 411 && j[0].day == 24 && j[1] == JournalPage{});
	PT_CHECK(!script::journal::open(j, first, 5) && j[0].zone == 411);
	script::journal::write(j[0], deed(Kind::UsedPc));
	const JournalPage old = j[0];
	PT_CHECK(script::journal::open(j, next, 5) && j[0].zone == 5 && holds(j[0], {}) && j[1] == old);
	for (std::uint8_t d = 1; d < 9; ++d) {
		PT_CHECK(script::journal::open(j, {27, 1, 0, d}, 1));
	}
	PT_CHECK(j[9] == old && script::journal::open(j, first, 1) && j[9].day == 25);  // earlier days too; the tenth is lost
}

void list() {
	JournalPage p{};
	script::journal::write(p, deed(Kind::Bought));
	script::journal::write(p, deed(Kind::Bought));
	PT_CHECK(holds(p, {deed(Kind::Bought)}));
	script::journal::write(p, deed(Kind::NewTown, 3));
	script::journal::write(p, deed(Kind::NewTown, 3));
	script::journal::write(p, deed(Kind::NewTown, 4));
	script::journal::write(p, deed(Kind::Bought));  // only the last line is compared
	const JournalPage full = p;
	PT_CHECK(holds(p, {deed(Kind::Bought), deed(Kind::NewTown, 3), deed(Kind::NewTown, 4), deed(Kind::Bought)}));
	script::journal::write(p, deed(Kind::Bought));
	PT_CHECK(p == full);
	script::journal::write(p, deed(Kind::UsedPc));
	PT_CHECK(holds(p, {deed(Kind::NewTown, 3), deed(Kind::NewTown, 4), deed(Kind::Bought), deed(Kind::UsedPc)}));

	JournalPage gym{};
	script::journal::write(gym, deed(Kind::GymTooHard, 2));
	script::journal::write(gym, deed(Kind::GymTooHard, 3));
	script::journal::write(gym, deed(Kind::BeatLeader, 2, 77));
	PT_CHECK(holds(gym, {deed(Kind::GymTooHard, 3), deed(Kind::BeatLeader, 2, 77)}));
}

void lines() {
	JournalPage p{};
	script::journal::met(p, {.species = 396, .gender = 1, .time = 3, .minutes = 14, .caught = true});
	PT_CHECK(p.pokemonKind == 1 && p.pokemonSpecies == 396 && p.pokemonLook == (1 | 3 << 2 | 1 << 6));
	script::journal::met(p, {.species = 5, .minutes = 59});
	PT_CHECK(p.pokemonKind == 2 && p.pokemonLook == 0);
	script::journal::beat(p, 246, 9);
	PT_CHECK(p.trainer == 493 && p.trainerZone == 9);
}

}  // namespace

int main() {
	pages();
	list();
	lines();
	return test::finish("journal_test");
}
