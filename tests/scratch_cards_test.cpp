// Command 738's scratch cards (sim/scratch_cards.h; docs/re/script-commands/700-799.md, Commands 738, 739 and 740):
// how a card is drawn, scratched and won, on a made-up item table, and with PT_ROM the LCRNG after each of three cards
// as the game left it (tools/harness/menu_scratch_cards.py).

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "rom_fixture.h"
#include "sim/scratch_cards.h"

using namespace pt;
namespace scratch = sim::scratch;

namespace {

constexpr std::uint16_t kFirstItem = 1000;

scratch::Items items() {
	scratch::Items out{};
	for (std::size_t i = 0; i < out.size(); ++i) {
		out[i] = static_cast<std::uint16_t>(kFirstItem + i);
	}
	return out;
}

// The rule of menu_scratch_cards.py, which gave the game's cards, on these items.
void drawn() {
	sim::Lcg rng{0};
	const scratch::Card card = scratch::make(items(), rng);
	PT_CHECK((card.spots == std::array<std::uint8_t, 9>{4, 1, 2, 1, 1, 4, 2, 3, 3}));
	PT_CHECK((card.prizes == std::array<std::uint16_t, 4>{scratch::kSpecialItem, 1007, 1021, 1014}));
	PT_CHECK(rng.state == 2824185986);
	rng.state = 0x12345678;
	const scratch::Card other = scratch::make(items(), rng);
	PT_CHECK((other.spots == std::array<std::uint8_t, 9>{2, 0, 3, 2, 4, 2, 4, 0, 3}));
	PT_CHECK((other.prizes == std::array<std::uint16_t, 4>{1004, scratch::kSpecialItem, 1002, 1001}));
	PT_CHECK(rng.state == 4094009970);
}

// Any state gives two wilds, a symbol three times and two twice, and four different prizes, one the special item.
void everyCard() {
	sim::Lcg rng{1};
	for (int i = 0; i < 2000; ++i) {
		const scratch::Card card = scratch::make(items(), rng);
		std::array<std::ptrdiff_t, 5> counts{};
		for (std::uint8_t s = 0; s < counts.size(); ++s) {
			counts[s] = std::ranges::count(card.spots, s);
		}
		PT_CHECK(counts[scratch::kWild] == 2);
		std::ranges::sort(counts);
		PT_CHECK((counts == std::array<std::ptrdiff_t, 5>{0, 2, 2, 2, 3}));
		auto prizes = card.prizes;
		std::ranges::sort(prizes);
		PT_CHECK(std::ranges::adjacent_find(prizes) == prizes.end() && prizes[0] == scratch::kSpecialItem);
	}
}

void wins() {
	const scratch::Card card{{4, 1, 2, 1, 1, 4, 2, 3, 3}, {scratch::kSpecialItem, 1007, 1021, 1014}};
	using Shown = std::array<std::uint8_t, scratch::kPicks>;
	const auto won = [&card](Shown s) { return scratch::won(card, s); };
	PT_CHECK((won({1, 3, 4}) == scratch::Prize{1007, scratch::kWon}));
	PT_CHECK((won({0, 2, 6}) == scratch::Prize{1021, scratch::kWon}));  // a wild first
	PT_CHECK((won({0, 5, 8}) == scratch::Prize{1014, scratch::kWon}));  // two wilds
	PT_CHECK(won({1, 3, 2}) == scratch::Prize{});
	PT_CHECK(won({0, 1, 2}) == scratch::Prize{});  // a wild between two symbols
	const scratch::Card special{{4, 0, 0, 0, 1, 1, 2, 2, 4}, {scratch::kSpecialItem, 1, 2, 3}};
	PT_CHECK((scratch::won(special, Shown{1, 2, 3}) == scratch::Prize{scratch::kSpecialItem, scratch::kSpecialWon}));
}

// Rubs `spot`'s middle row by row; returns the rubs until it counts, 0 if it never does.
int rubbed(scratch::Film &film, std::size_t spot) {
	const scratch::Area area = scratch::middleOf(spot);
	int rubs = 0;
	for (std::int32_t y = area.y; y < area.y + area.height; ++y) {
		for (std::int32_t x = area.x; x < area.x + area.width; ++x) {
			++rubs;
			if (film.rub(x, y)) {
				return rubs;
			}
		}
	}
	return 0;
}

void film() {
	scratch::Film film;
	PT_CHECK(scratch::spotAt(32, 21) == 0 && scratch::spotAt(88, 53) == 0 && scratch::spotAt(226, 147) == 8);
	PT_CHECK(scratch::spotAt(31, 21) == scratch::kSpots && scratch::spotAt(89, 21) == scratch::kSpots &&
			 scratch::spotAt(-1, -1) == scratch::kSpots);
	PT_CHECK(!film.rub(95, 30) && !film.cleared(95, 30));  // between two spots
	PT_CHECK(!film.rub(50, 30) && film.open(0) && film.cleared(47, 27) && film.cleared(52, 32) && !film.cleared(53, 30) &&
			 !film.cleared(46, 30));
	// 25 wide, the pen's first row clears 3 of the middle's rows, each next one more: 380 of 500 are 15 rows and a bit.
	const int rubs = rubbed(film, 4);
	PT_CHECK(rubs > 12 * 25 && rubs <= 14 * 25 && film.count() == 1 && film.shown()[0] == 4);
	PT_CHECK(rubbed(film, 8) > 0 && film.count() == 2);
	// Three are open: a fourth does nothing, and the first, only touched so far, still can be.
	PT_CHECK(rubbed(film, 2) == 0 && !film.open(2) && !film.cleared(200, 35));
	PT_CHECK(rubbed(film, 0) > 0 && film.count() == 3 && film.shown() == (std::array<std::uint8_t, 3>{4, 8, 0}));
	PT_CHECK(rubbed(film, 0) == 1 && film.count() == 3);  // counts once
}

void gamesCards() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("scratch_cards_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	auto table = scratch::readItems(*image);
	PT_CHECK(table.has_value());
	if (!table) {
		return;
	}
	sim::Lcg rng{0x36EA518D};
	for (const std::uint32_t after : {0x92A75380u, 0xB1EF283Cu, 0x2A2C6D62u}) {
		(void)scratch::make(*table, rng);
		PT_CHECK(rng.state == after);
	}
	std::printf("scratch_cards_test: three cards leave the LCRNG as the game does\n");
}

}  // namespace

int main() {
	drawn();
	everyCard();
	wins();
	film();
	gamesCards();
	return pt::test::finish("scratch_cards_test");
}
