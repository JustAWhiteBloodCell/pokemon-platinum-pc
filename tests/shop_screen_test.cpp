// The mart's screen (docs/design/shop-screen.md): its menu, list, quantity box, YES/NO, lines and selling, on a
// stock, prices and a bag built here.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <initializer_list>
#include <vector>

#include "apps/shop_screen.h"
#include "rom_fixture.h"

using namespace pt;
using apps::ShopStage;
using input::Action;

namespace {

input::Actions press(std::initializer_list<Action> actions) {
	input::Actions out;
	for (const Action a : actions) {
		out.set(static_cast<std::size_t>(a));
	}
	return out;
}

std::vector<std::uint8_t> pockets() {
	std::vector<std::uint8_t> p(30, 0);
	p[3] = 1;
	p[4] = 2;
	p[12] = 2;
	return p;
}

std::vector<std::uint16_t> prices() {
	std::vector<std::uint16_t> p(30, 0);
	for (std::uint16_t i = 1; i < 20; ++i) {
		p[i] = static_cast<std::uint16_t>(100 * i);
	}
	p[4] = 200;
	p[3] = 300;
	p[25] = 0;
	return p;
}

struct Mart {
	std::vector<std::uint8_t> pockets = ::pockets();
	std::vector<std::uint16_t> prices = ::prices();
	sim::bag::Bag bag{};
	std::uint32_t money = 3000;
	apps::ShopFacts facts() const {
		return {money, &bag, prices, pockets, [](const apps::ShopLine &l) {
					return static_cast<std::uint8_t>(l.bank == apps::kMartBank && l.entry == apps::kMartThanks ? 2 : 1);
				}};
	}
	std::optional<apps::ShopDeal> step(apps::ShopScreen &s, std::initializer_list<Action> keys) const {
		return apps::stepShopScreen(s, facts(), press(keys));
	}
};

void menu() {
	Mart m;
	apps::ShopScreen s = apps::openShopScreen({3, 4, 5});
	PT_CHECK(s.stage == ShopStage::Menu && !s.line);
	(void)m.step(s, {Action::Up});
	PT_CHECK(s.menu == 0 && s.sounds.empty());
	(void)m.step(s, {Action::Down});
	(void)m.step(s, {Action::Down});
	(void)m.step(s, {Action::Down});
	PT_CHECK(s.menu == 2 && s.sounds.empty());
	(void)m.step(s, {Action::Confirm});
	PT_CHECK(s.stage == ShopStage::Told && s.line->entry == apps::kMartBye && !s.closed);
	(void)m.step(s, {Action::Confirm});
	PT_CHECK(s.closed && s.stage == ShopStage::Closed);
	apps::ShopScreen b = apps::openShopScreen({3});
	(void)m.step(b, {Action::Cancel});
	(void)m.step(b, {Action::Cancel});
	PT_CHECK(b.closed);
}

void list() {
	Mart m;
	std::vector<std::uint16_t> stock;
	for (std::uint16_t i = 5; i < 16; ++i) {
		stock.push_back(i);
	}
	apps::ShopScreen s = apps::openShopScreen(stock);  // 11 items and CANCEL
	(void)m.step(s, {Action::Confirm});
	PT_CHECK(s.stage == ShopStage::List && !s.line);
	(void)m.step(s, {Action::Up});
	PT_CHECK(s.place == (apps::PocketPlace{0, 0}) && s.sounds.empty());
	// Down: rows 0-4, then the list scrolls until its end shows, then rows 5 and 6.
	std::vector<apps::PocketPlace> seen;
	for (int k = 0; k < 13; ++k) {
		(void)m.step(s, {Action::Down});
		seen.push_back(s.place);
	}
	PT_CHECK(seen[3] == (apps::PocketPlace{0, 4}) && seen[4] == (apps::PocketPlace{1, 4}) &&
			 seen[8] == (apps::PocketPlace{5, 4}) && seen[9] == (apps::PocketPlace{5, 5}) &&
			 seen[10] == (apps::PocketPlace{5, 6}) && seen[12] == (apps::PocketPlace{5, 6}));
	(void)m.step(s, {Action::Confirm});  // CANCEL
	PT_CHECK(s.stage == ShopStage::Menu && s.line->entry == apps::kMartAgain);
}

void buying() {
	Mart m;
	apps::ShopScreen s = apps::openShopScreen({3, 19});
	(void)m.step(s, {Action::Confirm});
	(void)m.step(s, {Action::Down});
	(void)m.step(s, {Action::Confirm});  // 1900 each with 3000: one at most
	PT_CHECK(s.stage == ShopStage::Count && s.most == 1);
	(void)m.step(s, {Action::Cancel});
	(void)m.step(s, {Action::Up});
	(void)m.step(s, {Action::Confirm});  // 300 each: ten at most
	PT_CHECK(s.stage == ShopStage::Count && s.line->entry == apps::kMartHowMany && s.count == 1 && s.most == 10);
	(void)m.step(s, {Action::Down});
	PT_CHECK(s.count == 10 && s.sounds == std::vector<std::uint16_t>{apps::kShopMoveSound});
	(void)m.step(s, {Action::Left});
	PT_CHECK(s.count == 1);
	(void)m.step(s, {Action::Left});
	PT_CHECK(s.count == 1 && s.sounds.empty());
	(void)m.step(s, {Action::Right});
	PT_CHECK(s.count == 10);
	(void)m.step(s, {Action::Up});
	(void)m.step(s, {Action::Up});
	(void)m.step(s, {Action::Up});
	PT_CHECK(s.count == 3);
	(void)m.step(s, {Action::Confirm});
	PT_CHECK(s.stage == ShopStage::Confirm && s.line->entry == apps::kMartTotal && s.yesNo == 0);
	auto deal = m.step(s, {Action::Confirm});
	PT_CHECK(deal == (apps::ShopDeal{apps::ShopDeal::Kind::Buy, 3, 3, 900}));
	apps::shopDealt(s, *deal, true, false);
	PT_CHECK(s.stage == ShopStage::Told && s.line->entry == apps::kMartThanks &&
			 s.sounds.back() == apps::kShopRegisterSound);
	(void)m.step(s, {Action::Confirm});
	PT_CHECK(s.stage == ShopStage::Told && s.line->page == 1);
	(void)m.step(s, {Action::Confirm});
	PT_CHECK(s.stage == ShopStage::List && !s.line);

	// Too little money: the line, then the list.
	Mart poor;
	poor.money = 100;
	apps::ShopScreen p = apps::openShopScreen({3});
	(void)poor.step(p, {Action::Confirm});
	(void)poor.step(p, {Action::Confirm});
	PT_CHECK(p.stage == ShopStage::Told && p.line->entry == apps::kMartPoor && p.after == ShopStage::List);
	// No room: after the quantity.
	Mart full;
	full.bag[1] = {{3, 999}};
	apps::ShopScreen f = apps::openShopScreen({3});
	(void)full.step(f, {Action::Confirm});
	(void)full.step(f, {Action::Confirm});
	(void)full.step(f, {Action::Confirm});
	PT_CHECK(f.stage == ShopStage::Told && f.line->entry == apps::kMartNoRoom);
	// NO goes back to the list; a Premier Ball's line after the thanks.
	apps::ShopScreen n = apps::openShopScreen({4});
	(void)m.step(n, {Action::Confirm});
	(void)m.step(n, {Action::Confirm});
	(void)m.step(n, {Action::Right});
	(void)m.step(n, {Action::Confirm});
	(void)m.step(n, {Action::Down});
	PT_CHECK(!m.step(n, {Action::Confirm}) && n.stage == ShopStage::List);
	(void)m.step(n, {Action::Confirm});
	(void)m.step(n, {Action::Right});
	(void)m.step(n, {Action::Confirm});
	deal = m.step(n, {Action::Confirm});
	PT_CHECK(deal && deal->count == 11 && deal->money == 2200);
	apps::shopDealt(n, *deal, true, true);
	(void)m.step(n, {Action::Confirm});
	(void)m.step(n, {Action::Confirm});
	PT_CHECK(n.line && n.line->entry == apps::kMartBonus);
	(void)m.step(n, {Action::Confirm});
	PT_CHECK(n.stage == ShopStage::List);
}

void selling() {
	Mart m;
	m.bag[1] = {{3, 5}};
	m.bag[0] = {{1, 1}, {25, 2}};
	apps::ShopScreen s = apps::openShopScreen({3});
	(void)m.step(s, {Action::Down});
	(void)m.step(s, {Action::Confirm});
	PT_CHECK(s.stage == ShopStage::Selling && s.pockets);
	(void)m.step(s, {Action::Confirm});  // item 1, the only one: the offer at once
	PT_CHECK(s.stage == ShopStage::SellConfirm && s.line == (apps::ShopLine{apps::kSellBank, apps::kSellOffer}) &&
			 s.unit == 50 && s.count == 1);
	(void)m.step(s, {Action::Cancel});
	PT_CHECK(s.stage == ShopStage::Selling);
	(void)m.step(s, {Action::Down});
	(void)m.step(s, {Action::Confirm});  // item 25: no price
	PT_CHECK(s.stage == ShopStage::Told && s.line->entry == apps::kSellRefused);
	(void)m.step(s, {Action::Confirm});
	(void)m.step(s, {Action::Right});  // Medicine
	(void)m.step(s, {Action::Confirm});
	PT_CHECK(s.stage == ShopStage::SellCount && s.line->entry == apps::kSellHowMany && s.most == 5 && s.unit == 150);
	(void)m.step(s, {Action::Up});
	(void)m.step(s, {Action::Up});
	(void)m.step(s, {Action::Confirm});
	auto deal = m.step(s, {Action::Confirm});
	PT_CHECK(deal == (apps::ShopDeal{apps::ShopDeal::Kind::Sell, 3, 3, 450}));
	apps::shopDealt(s, *deal, true, false);
	PT_CHECK(s.line->entry == apps::kSellDone);
	(void)m.step(s, {Action::Confirm});
	PT_CHECK(s.stage == ShopStage::Selling && s.pockets);
	(void)m.step(s, {Action::Cancel});
	PT_CHECK(s.stage == ShopStage::Menu && !s.pockets && s.line->entry == apps::kMartAgain);
}

// The mart in play on the player's ROM: list 8 opens from the game's shop, a Potion is bought through the game, and
// SEE YA! closes the game's shop.
void inPlay() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("shop_screen_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 3;
	options.money = 1000;
	auto game = apps::Game::create(*image, options);
	auto shop = apps::ShopPlay::create(tree);
	PT_CHECK(game && shop);
	if (!game || !shop) {
		return;
	}
	PT_CHECK(shop->step(**game, {}) == false && !shop->open());  // no shop open
	options.scripts.shop = script::Shop{false, 8};
	auto opened = apps::Game::create(*image, options);
	PT_CHECK(opened.has_value());
	if (!opened) {
		return;
	}
	apps::Game &o = **opened;
	PT_CHECK(shop->step(o, {}) == true && shop->open());
	for (const Action a : {Action::Confirm, Action::Confirm, Action::Confirm}) {  // BUY, the Potion, one
		PT_CHECK(shop->step(o, press({a})) == true);
	}
	PT_CHECK(o.wild().money == 1000);
	PT_CHECK(shop->step(o, press({Action::Confirm})) == true);  // YES
	PT_CHECK(o.wild().money == 700 && sim::bag::count(o.wild().bag, o.itemPockets(), 17) == 1);
	PT_CHECK(!shop->sounds().empty() && shop->sounds().back() == apps::kShopRegisterSound);
	for (int i = 0; i < 4 && shop->open(); ++i) {  // the two pages of the thanks, back to the menu, SEE YA!
		(void)shop->step(o, press({Action::Cancel}));
	}
	PT_CHECK(o.scripts().shop && shop->open());
	(void)shop->step(o, press({Action::Confirm}));  // the goodbye
	PT_CHECK(!o.scripts().shop && !shop->open());
}

}  // namespace

// The shops of goods (shop-screen.md, Shops of goods): goods have BUY and SEE YA!, and go one at a time straight to the
// total, to the PC or to "the PC is full"; seals have the quantity box and their own lines; the Battle Points' menu is
// YES and NO, with its own lines and the points as the funds.
void goodsShops() {
	using sim::mart::GoodsKind;
	Mart m;
	apps::ShopScreen g = apps::openGoodsScreen(GoodsKind::Goods, {7, 8}, {{500, 7, 0x91}, {1000, 8, 0x92}});
	PT_CHECK(g.stage == ShopStage::Menu && g.line && g.line->entry == apps::kMartAgain);
	(void)m.step(g, {Action::Down});
	(void)m.step(g, {Action::Down});
	PT_CHECK(g.menu == 1);
	(void)m.step(g, {Action::Up});
	(void)m.step(g, {Action::Confirm});
	PT_CHECK(g.stage == ShopStage::List);
	(void)m.step(g, {Action::Confirm});
	PT_CHECK(g.stage == ShopStage::Confirm && g.count == 1 && g.unit == 500 && g.line->entry == apps::kMartTotal);
	auto deal = m.step(g, {Action::Confirm});
	PT_CHECK(deal && deal->item == 7 && deal->count == 1 && deal->money == 500);
	apps::shopDealt(g, *deal, true, false);
	PT_CHECK(g.line->entry == apps::kGoodsSent);
	(void)m.step(g, {Action::Confirm});
	(void)m.step(g, {Action::Confirm});
	deal = m.step(g, {Action::Confirm});
	apps::shopDealt(g, *deal, false, false);
	PT_CHECK(g.line->entry == apps::kGoodsFull);
	(void)m.step(g, {Action::Confirm});
	(void)m.step(g, {Action::Cancel});
	(void)m.step(g, {Action::Cancel});
	PT_CHECK(g.stage == ShopStage::Told && g.line->entry == apps::kMartBye);

	apps::ShopScreen seals = apps::openGoodsScreen(GoodsKind::Seals, {1}, {{50, 1, 0}});
	(void)m.step(seals, {Action::Confirm});
	(void)m.step(seals, {Action::Confirm});
	PT_CHECK(seals.stage == ShopStage::Count && seals.most == 60 && seals.line->entry == apps::kMartHowMany);
	(void)m.step(seals, {Action::Up});
	(void)m.step(seals, {Action::Confirm});
	deal = m.step(seals, {Action::Confirm});
	PT_CHECK(deal && deal->count == 2 && deal->money == 100);
	apps::shopDealt(seals, *deal, false, false);
	PT_CHECK(seals.line->entry == apps::kSealsFull);

	apps::ShopScreen points = apps::openGoodsScreen(GoodsKind::Points, {333, 334}, {{32, 0, 0}, {5000, 0, 0}});
	PT_CHECK(!points.line);
	Mart p;
	p.money = 100;  // the points
	p.pockets.resize(400, 0);
	(void)p.step(points, {Action::Confirm});
	(void)p.step(points, {Action::Confirm});
	PT_CHECK(points.stage == ShopStage::Count && points.most == 3 && points.line->entry == apps::kPointsHowMany);
	(void)p.step(points, {Action::Confirm});
	PT_CHECK(points.stage == ShopStage::Confirm && points.line->entry == apps::kPointsTotal);
	(void)p.step(points, {Action::Cancel});
	(void)p.step(points, {Action::Down});
	(void)p.step(points, {Action::Confirm});
	PT_CHECK(points.stage == ShopStage::Told && points.line->entry == apps::kPointsPoor);
	(void)p.step(points, {Action::Confirm});
	(void)p.step(points, {Action::Cancel});
	PT_CHECK(points.stage == ShopStage::Menu && !points.line);
	(void)p.step(points, {Action::Down});
	(void)p.step(points, {Action::Confirm});
	PT_CHECK(points.line->entry == apps::kPointsBye);
}

int main() {
	goodsShops();
	menu();
	list();
	buying();
	selling();
	inPlay();
	return test::finish("shop_screen_test");
}
