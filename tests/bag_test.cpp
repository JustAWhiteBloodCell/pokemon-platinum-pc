// The bag's rules (docs/re/items.md, The bag's rules) on bags and pocket tables built here.

#include <cstdint>
#include <vector>

#include "rom_fixture.h"
#include "sim/bag.h"

using namespace pt;
using sim::bag::Bag;

namespace {

// Item 1 in Items, 2 in TMs & HMs, 3 in Medicine, 4 named by no pocket (8), 5 in TMs & HMs, 6 in Items.
const std::vector<std::uint8_t> pockets{0, 0, 3, 1, 8, 3, 0};

void counts() {
	Bag b;
	b[0] = {{1, 5}, {1, 7}, {3, 2}};  // item 3 out of its pocket
	PT_CHECK(sim::bag::count(b, pockets, 1) == 5 && sim::bag::count(b, pockets, 3) == 0);
	PT_CHECK(!sim::bag::count(b, pockets, 4) && !sim::bag::count(b, pockets, 0));
}

void room() {
	Bag b;
	// A new slot: the limit is not checked.
	PT_CHECK(sim::bag::room(b, pockets, 1, 1000) == true && sim::bag::room(b, pockets, 2, 100) == true);
	b[0] = {{1, 990}, {1, 5}};
	PT_CHECK(sim::bag::room(b, pockets, 1, 9) == true && sim::bag::room(b, pockets, 1, 10) == false);
	b[3] = {{2, 98}};
	PT_CHECK(sim::bag::room(b, pockets, 2, 1) == true && sim::bag::room(b, pockets, 2, 2) == false);
	b[1].assign(formats::pocketSlots[1], {9, 1});  // Medicine full of another item
	PT_CHECK(sim::bag::room(b, pockets, 3, 1) == false);
	PT_CHECK(!sim::bag::room(b, pockets, 4, 1) && !sim::bag::room(b, pockets, 7, 1) && !sim::bag::room(b, pockets, 0, 1));
}

void addAndTake() {
	Bag b;
	PT_CHECK(sim::bag::add(b, pockets, 3, 2).has_value() && sim::bag::add(b, pockets, 3, 4).has_value());
	PT_CHECK(b[1].size() == 1 && b[1][0].count == 6);
	PT_CHECK(sim::bag::add(b, pockets, 1, 1).has_value() && b[0].size() == 1);
	const Bag before = b;
	PT_CHECK(!sim::bag::add(b, pockets, 3, 994) && b == before);
	PT_CHECK(!sim::bag::take(b, pockets, 3, 7) && !sim::bag::take(b, pockets, 2, 1) && b == before);
	PT_CHECK(sim::bag::take(b, pockets, 3, 2).has_value() && sim::bag::count(b, pockets, 3) == 4);
	PT_CHECK(sim::bag::take(b, pockets, 3, 4).has_value() && b[1].empty());
	// TMs & HMs sorted by item after a give; Items kept in the order given.
	PT_CHECK(sim::bag::add(b, pockets, 5, 1).has_value() && sim::bag::add(b, pockets, 2, 1).has_value());
	PT_CHECK(b[3].size() == 2 && b[3][0].item == 2 && b[3][1].item == 5);
	PT_CHECK(sim::bag::add(b, pockets, 6, 1).has_value() && b[0].size() == 2 && b[0][0].item == 1 && b[0][1].item == 6);
}

}  // namespace

int main() {
	counts();
	room();
	addAndTake();
	return test::finish("bag_test");
}
