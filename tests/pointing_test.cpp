// The mouse as presses (docs/design/controls.md, Party, bag, Pokédex, boxes, the trainer card): the spots' hit test,
// and the party screen's members and CANCEL.

#include "apps/party_screen.h"
#include "apps/pointing.h"
#include "rom_fixture.h"

using namespace pt;

namespace {

input::Actions press(input::Action a) { return apps::pointing::with({}, a); }

input::Pointer at(int x, int y, bool clicked, bool moved = false) {
	return {std::array<float, 2>{(static_cast<float>(x) + 0.5f) / 256.0f, (static_cast<float>(y) + 0.5f) / 192.0f},
			moved, clicked, clicked};
}

void spots() {
	using apps::pointing::Spot;
	const std::array<Spot, 2> two{{{0, 0, 10, 10}, {10, 0, 10, 10}}};
	PT_CHECK(apps::pointing::spotAt(two, at(12, 5, false)) == 1u);
	PT_CHECK(!apps::pointing::spotAt(two, at(25, 5, false)));
	PT_CHECK(!apps::pointing::spotAt(two, input::Pointer{}));
	PT_CHECK(apps::pointing::clickedIn(two[0], at(3, 3, true)) && !apps::pointing::clickedIn(two[0], at(3, 3, false)));
}

// Three members: moving over the third's panel (tile (0, 6)) puts the cursor there without a press; a click on the
// second's (tile (16, 1)) puts it there and presses Confirm; a click on CANCEL's box is the stop after the members; a
// click on an empty panel does nothing.
void party() {
	std::uint8_t cursor = 0;
	PT_CHECK(apps::pointedParty(cursor, 3, {}, at(40, 6 * 8 + 20, false, true)) == input::Actions{} && cursor == 2);
	PT_CHECK(apps::pointedParty(cursor, 3, {}, at(16 * 8 + 40, 8 + 20, true)) == press(input::Action::Confirm) &&
			 cursor == 1);
	PT_CHECK(apps::pointedParty(cursor, 3, {}, at(232, 176, true)) == press(input::Action::Confirm) && cursor == 3);
	PT_CHECK(apps::pointedParty(cursor, 3, {}, at(16 * 8 + 40, 7 * 8 + 20, true)) == input::Actions{} && cursor == 3);
}

// A menu window's rows from 8 under its top, 16 high; moving over one puts the cursor there, a click confirms; a
// click while a message waits goes on.
void rows() {
	PT_CHECK(apps::pointing::rowAt(at(50, 8 + 16 + 3, false), 40, 0, 80, 3) == 1u);
	PT_CHECK(!apps::pointing::rowAt(at(50, 4, false), 40, 0, 80, 3) && !apps::pointing::rowAt(at(20, 12, false), 40, 0, 80, 3));
	std::uint8_t cursor = 0;
	PT_CHECK(apps::pointing::pickRow(cursor, std::optional<std::size_t>{2}, {}, at(0, 0, false, true)) ==
				 input::Actions{} && cursor == 2);
	PT_CHECK(apps::pointing::pickRow(cursor, std::optional<std::size_t>{1}, {}, at(0, 0, true)) ==
				 press(input::Action::Confirm) && cursor == 1);
	PT_CHECK(apps::pointing::goesOn({}, at(5, 5, true)) == press(input::Action::Confirm));
	PT_CHECK(apps::pointing::goesOn({}, at(5, 5, false)) == input::Actions{});
}

}  // namespace

int main() {
	spots();
	rows();
	party();
	return test::finish("pointing_test");
}
