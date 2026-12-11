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

using sim::mart::GoodsKind;
using sim::mart::GoodsRefusal;

// ARM9 and overlay 7 code laid out as the game's: the list tables, goods 3 at 500, seal 1 at 50 and seal 2 at 70, and
// item 2 at 32 points; the lists 329's [3], [] and 330's [1, 2] then six [1]; 728's [2] and [].
constexpr std::uint32_t kArm9Ram = 0x020EC000, kPointsRam = 0x0224F000;
test::Blob arm9Code() {
	test::Blob b(0x15000, 0);
	const auto at = [](std::uint32_t address) { return address - kArm9Ram; };
	test::put32(b, at(sim::mart::kGoodsTable) + 3 * sim::mart::kGoodsRow, 500);
	test::put16(b, at(sim::mart::kSealTable) + sim::mart::kSealRow + sim::mart::kSealPriceAt, 50);
	test::put16(b, at(sim::mart::kSealTable) + 2 * sim::mart::kSealRow + sim::mart::kSealPriceAt, 70);
	b[at(sim::mart::kSealTable) + 2 * sim::mart::kSealRow + sim::mart::kSealNameAt] = 9;
	std::uint32_t list = 0x02100C00;
	const auto put = [&](std::uint32_t word, std::vector<std::uint16_t> numbers) {
		test::put32(b, at(word), list);
		numbers.push_back(sim::mart::kListEnd);
		for (const std::uint16_t n : numbers) {
			test::put16(b, at(list), n);
			list += 2;
		}
	};
	put(sim::mart::kPointsLists, {2});
	put(sim::mart::kPointsLists + 4, {});
	put(sim::mart::kGoodsLists, {3});
	put(sim::mart::kGoodsLists + 4, {});
	put(sim::mart::kGoodsLists + 8, {1, 2});
	for (std::uint32_t k = 1; k < sim::mart::kSealListCount; ++k)
		put(sim::mart::kGoodsLists + 8 + 4 * k, {1});
	return b;
}
test::Blob pointsCode() {
	test::Blob b(0x500, 0);
	test::put16(b, sim::mart::kPointsTable - kPointsRam, 2);
	test::put16(b, sim::mart::kPointsTable - kPointsRam + 2, 32);
	return b;
}

void goodsRead() {
	const test::Blob arm9 = arm9Code(), points = pointsCode();
	auto d = sim::mart::parseGoods(arm9, kArm9Ram, points, kPointsRam);
	PT_CHECK(d.has_value());
	if (!d)
		return;
	PT_CHECK((d->goodsLists == std::vector<std::vector<std::uint16_t>>{{3}, {}}) && d->sealLists.size() == 7);
	PT_CHECK((d->sealLists[0] == std::vector<std::uint16_t>{1, 2}));
	PT_CHECK((d->pointsLists[0] == std::vector<std::uint16_t>{2}));
	PT_CHECK(d->goodsPrices[3] == 500 && d->seals[2].price == 70 && d->seals[2].name == 9);
	PT_CHECK(sim::mart::goodsPrice(*d, GoodsKind::Points, 2) == 32u && !sim::mart::goodsPrice(*d, GoodsKind::Goods, 4));
	PT_CHECK(sim::mart::goodsList(*d, GoodsKind::Seals, 6).has_value() && !sim::mart::goodsList(*d, GoodsKind::Seals, 7));
	// Cut short, or a list with no end, or a list naming a seal past the table: refused.
	const test::Blob cut(arm9.begin(), arm9.begin() + 0x10000);
	PT_CHECK(!sim::mart::parseGoods(cut, kArm9Ram, points, kPointsRam));
	PT_CHECK(!sim::mart::parseGoods(arm9, kArm9Ram, test::Blob(points.begin(), points.begin() + 0x400), kPointsRam));
	test::Blob endless = arm9;
	for (std::size_t i = 0x02100C00 - kArm9Ram; i < endless.size(); ++i)
		endless[i] = 1;
	PT_CHECK(!sim::mart::parseGoods(endless, kArm9Ram, points, kPointsRam));
	test::Blob far = arm9;
	test::put16(far, 0x02100C0E - kArm9Ram, sim::mart::kSealRecords);  // 330's first list's second seal
	PT_CHECK(!sim::mart::parseGoods(far, kArm9Ram, points, kPointsRam));
}

// The deals (tools/harness/shop_goods_buy.py): goods into the store's first empty byte for money, one at a time;
// seals added to the case for money up to 99 held with those on capsules; items into the bag for points.
void goodsBought() {
	const auto d = sim::mart::parseGoods(arm9Code(), kArm9Ram, pointsCode(), kPointsRam);
	if (!d)
		return;
	sim::mart::Holdings held;
	held.store[0] = 9;
	std::uint32_t money = 1000;
	Bag bag;
	const auto buy = [&](GoodsKind kind, std::uint16_t number, std::uint16_t n) {
		return sim::mart::buyGoods(*d, held, money, bag, pockets, kind, number, n);
	};
	PT_CHECK(buy(GoodsKind::Goods, 3, 1) == GoodsRefusal::None && held.store[1] == 3 && money == 500);
	PT_CHECK(!buy(GoodsKind::Goods, 3, 2) && buy(GoodsKind::Goods, 3, 1) == GoodsRefusal::None && money == 0);
	PT_CHECK(buy(GoodsKind::Goods, 3, 1) == GoodsRefusal::TooLittle);
	money = 10'000;
	held.store.fill(1);
	PT_CHECK(buy(GoodsKind::Goods, 3, 1) == GoodsRefusal::NoRoom && money == 10'000);

	PT_CHECK(sim::mart::goodsMost(*d, held, money, GoodsKind::Seals, 1) == std::uint16_t{99});
	PT_CHECK(buy(GoodsKind::Seals, 1, 3) == GoodsRefusal::None && held.seals[0] == 3 && money == 9850);
	held.capsules[0] = 1, held.capsules[sim::mart::kPlacementBytes] = 1;
	held.seals[0] = 97;
	PT_CHECK(sim::mart::sealsHeld(held, 1) == 99 && buy(GoodsKind::Seals, 1, 1) == GoodsRefusal::NoRoom);
	PT_CHECK(sim::mart::goodsMost(*d, held, 60, GoodsKind::Goods, 3) == std::uint16_t{0});

	held.points = 100;
	PT_CHECK(sim::mart::goodsMost(*d, held, 0, GoodsKind::Points, 2) == std::uint16_t{3});
	PT_CHECK(buy(GoodsKind::Points, 2, 3) == GoodsRefusal::None && held.points == 4 && bag[0][0].count == 3);
	PT_CHECK(buy(GoodsKind::Points, 2, 1) == GoodsRefusal::TooLittle && money == 9850);
	PT_CHECK(!buy(GoodsKind::Points, 1, 1));

	PT_CHECK(sim::mart::loadHoldings(sim::mart::saveHoldings(held)) == held);
	auto bytes = sim::mart::saveHoldings(held);
	bytes.pop_back();
	PT_CHECK(!sim::mart::loadHoldings(bytes));
}

}  // namespace

int main() {
	buying();
	selling();
	goodsRead();
	goodsBought();
	return test::finish("mart_test");
}
