// The bag's screen (docs/design/pocket-screen.md): its list's rows and scroll, pockets and sounds, against the run the
// spec records (tools/harness/pockets_list.py): twelve items in the first pocket, Down to the end and Up to the top.

#include <cstdio>

#include "apps/pocket_screen.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace {

input::Actions press(input::Action a) {
	input::Actions out;
	out.set(static_cast<std::size_t>(a));
	return out;
}

sim::bag::Bag twelve() {
	sim::bag::Bag bag;
	for (std::uint16_t i = 0; i < 12; ++i) {
		bag[0].push_back({static_cast<std::uint16_t>(17 + i), static_cast<std::uint16_t>(1 + 9 * i)});
	}
	return bag;
}

void list() {
	const sim::bag::Bag bag = twelve();
	apps::PocketScreen s = apps::openPocketScreen({}, bag);
	PT_CHECK(s.at.places[0] == (apps::PocketPlace{0, 1}));
	PT_CHECK(!apps::stepPocketScreen(s, bag, press(input::Action::Up)) && s.at.places[0] == (apps::PocketPlace{0, 1}) &&
			 s.sounds.empty());
	// Down 12 times: the row goes to 5, the list scrolls to 6, the row goes on to CLOSE BAG at 7; the sounds take turns.
	constexpr std::array<std::array<std::uint8_t, 2>, 12> downs{
		{{0, 2}, {0, 3}, {0, 4}, {0, 5}, {1, 5}, {2, 5}, {3, 5}, {4, 5}, {5, 5}, {6, 5}, {6, 6}, {6, 7}}};
	for (std::size_t i = 0; i < downs.size(); ++i) {
		PT_CHECK(!apps::stepPocketScreen(s, bag, press(input::Action::Down)));
		PT_CHECK(s.at.places[0] == (apps::PocketPlace{downs[i][0], downs[i][1]}));
		PT_CHECK(s.sounds == std::vector<std::uint16_t>{apps::kPocketCursorSounds[i % 3]});
	}
	PT_CHECK(!apps::stepPocketScreen(s, bag, press(input::Action::Down)) && s.sounds.empty());
	// Up 12 times: the row to 3, the list back to 0, the row to 1.
	constexpr std::array<std::array<std::uint8_t, 2>, 12> ups{
		{{6, 6}, {6, 5}, {6, 4}, {6, 3}, {5, 3}, {4, 3}, {3, 3}, {2, 3}, {1, 3}, {0, 3}, {0, 2}, {0, 1}}};
	for (const auto &[scroll, row] : ups) {
		PT_CHECK(!apps::stepPocketScreen(s, bag, press(input::Action::Up)) && s.at.places[0] == (apps::PocketPlace{scroll, row}));
	}
	PT_CHECK(!apps::stepPocketScreen(s, bag, press(input::Action::Up)) && s.sounds.empty());
	// Confirm chooses the item; on CLOSE BAG it closes.
	PT_CHECK(apps::stepPocketScreen(s, bag, press(input::Action::Confirm)) == std::uint16_t{17} && !s.closed &&
			 s.sounds == std::vector<std::uint16_t>{apps::kPocketChoiceSound});
	apps::PocketScreen empty = apps::openPocketScreen({}, sim::bag::Bag{});
	PT_CHECK(!apps::stepPocketScreen(empty, sim::bag::Bag{}, press(input::Action::Down)) &&
			 empty.at.places[0] == (apps::PocketPlace{0, 1}));
	PT_CHECK(!apps::stepPocketScreen(empty, sim::bag::Bag{}, press(input::Action::Confirm)) && empty.closed);
}

void pockets() {
	const sim::bag::Bag bag = twelve();
	apps::PocketScreen s = apps::openPocketScreen({}, bag);
	PT_CHECK(!apps::stepPocketScreen(s, bag, press(input::Action::Left)) && s.at.pocket == 7 &&
			 s.sounds == std::vector<std::uint16_t>{apps::kPocketSound});
	PT_CHECK(!apps::stepPocketScreen(s, bag, press(input::Action::Right)) && s.at.pocket == 0);
	PT_CHECK(!apps::stepPocketScreen(s, bag, press(input::Action::Right)) && s.at.pocket == 1);
	PT_CHECK(!apps::stepPocketScreen(s, bag, press(input::Action::Cancel)) && s.closed &&
			 s.sounds == std::vector<std::uint16_t>{apps::kPocketChoiceSound});
}

// The place kept between openings is fitted to the list now: a scroll of 2 and row 4 stay with twelve items; with
// two, the list cannot scroll and the cursor goes no further than CLOSE BAG.
void memory() {
	apps::PocketMemory kept;
	kept.places[0] = {2, 4};
	kept.pocket = 3;
	apps::PocketScreen s = apps::openPocketScreen(kept, twelve());
	PT_CHECK(s.at.places[0] == (apps::PocketPlace{2, 4}) && s.at.pocket == 3);
	sim::bag::Bag two;
	two[0] = {{17, 1}, {18, 2}};
	kept.places[0] = {6, 7};
	PT_CHECK(apps::openPocketScreen(kept, two).at.places[0] == (apps::PocketPlace{0, 3}));
	kept.places[0] = {0, 0};
	PT_CHECK(apps::openPocketScreen(kept, two).at.places[0] == (apps::PocketPlace{0, 1}));
}

}  // namespace

int main() {
	list();
	pockets();
	memory();
	return test::finish("pocket_screen_test");
}
