// Buying and selling at a mart (docs/design/shop-screen.md, The deal) on bags, prices and pockets built here.

#include <cstdint>
#include <vector>

#include "rom_fixture.h"
#include "sim/mart.h"

using namespace pt;
using sim::bag::Bag;

namespace {

// Items 1-13: 4 the Poké Ball and 12 the Premier Ball in the balls' pocket (2), 3 in Medicine (1), 13 a key item
// with no price, the rest in Items.
const std::vector<std::uint8_t> pockets{0, 0, 0, 1, 2, 0, 0, 0, 0, 0, 0, 0, 2, 7};
const std::vector<std::uint16_t> prices{0, 100, 0, 300, 200, 0, 0, 0, 0, 0, 0, 0, 200, 0};

void buying() {
	Bag b;
	std::uint32_t money = 3000;
	auto bought = sim::mart::buy(b, money, prices, pockets, 3, 4);
	PT_CHECK(bought == false && money == 1800 && b[1].size() == 1 && b[1][0].count == 4);
	// Too little money, no price, nothing asked, no room: nothing changes.
	const Bag before = b;
	PT_CHECK(!sim::mart::buy(b, money, prices, pockets, 3, 7) && money == 1800 && b == before);
	PT_CHECK(!sim::mart::buy(b, money, prices, pockets, 13, 1) && !sim::mart::buy(b, money, prices, pockets, 3, 0));
	PT_CHECK(!sim::mart::buy(b, money, prices, pockets, 20, 1) && money == 1800 && b == before);
	Bag full;
	full[1] = {{3, 999}};
	std::uint32_t rich = 999'999;
	PT_CHECK(!sim::mart::buy(full, rich, prices, pockets, 3, 1) && rich == 999'999);
	// Ten Poké Balls or more: a Premier Ball as well; nine: none.
	std::uint32_t m = 5000;
	Bag balls;
	PT_CHECK(sim::mart::buy(balls, m, prices, pockets, 4, 9) == false && balls[2].size() == 1);
	PT_CHECK(sim::mart::buy(balls, m, prices, pockets, 4, 10) == true && m == 5000 - 19 * 200);
	PT_CHECK(balls[2].size() == 2 && balls[2][0].count == 19 && balls[2][1].item == 12 && balls[2][1].count == 1);
}

void selling() {
	Bag b;
	b[1] = {{3, 5}};
	b[0] = {{1, 1}};
	std::uint32_t money = 3000;
	PT_CHECK(sim::mart::sell(b, money, prices, pockets, 3, 3) == 450u && money == 3450 && b[1][0].count == 2);
	PT_CHECK(sim::mart::sell(b, money, prices, pockets, 1, 1) == 50u && b[0].empty());
	const Bag before = b;
	PT_CHECK(!sim::mart::sell(b, money, prices, pockets, 3, 3) && b == before && money == 3500);
	PT_CHECK(!sim::mart::sell(b, money, prices, pockets, 13, 1) && !sim::mart::sell(b, money, prices, pockets, 3, 0));
	std::uint32_t most = 999'900;
	PT_CHECK(sim::mart::sell(b, most, prices, pockets, 3, 2) == 300u && most == 999'999);
}

}  // namespace

int main() {
	buying();
	selling();
	return test::finish("mart_test");
}
