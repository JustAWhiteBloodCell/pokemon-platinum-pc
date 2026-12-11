#include "apps/shop_screen.h"

#include <algorithm>
#include <string>
#include <utility>

#include "apps/menu_draw.h"
#include "formats/item.h"

namespace pt::apps {

using rom::Result;

namespace {

using input::Action;

void tell(ShopScreen &screen, ShopLine line, ShopStage after, std::optional<ShopLine> next = std::nullopt) {
	screen.line = line;
	screen.next = next;
	screen.after = after;
	screen.stage = ShopStage::Told;
}

using sim::mart::GoodsKind;

bool sells(const ShopScreen &screen, GoodsKind kind) { return screen.goods == kind; }

// The line the menu shows: the Battle Points' none, the others "anything else?".
std::optional<ShopLine> menuLine(const ShopScreen &screen) {
	return sells(screen, GoodsKind::Points) ? std::nullopt : std::optional(ShopLine{kMartBank, kMartAgain});
}

void toMenu(ShopScreen &screen) {
	screen.stage = ShopStage::Menu;
	screen.line = menuLine(screen);
}

// The menu's last entry, its goodbye: SEE YA! after BUY and SELL; a shop of goods has no SELL, the Battle Points'
// YES and NO.
std::uint8_t menuLast(const ShopScreen &screen) { return screen.goods ? 1 : 2; }

// Up and Down by one, round from one end to the other; Right and Left by ten, stopping at the ends.
void countKeys(ShopScreen &screen, const input::Actions &pressed) {
	const std::uint16_t before = screen.count, most = std::max<std::uint16_t>(1, screen.most);
	std::uint16_t &n = screen.count;
	if (input::has(pressed, Action::Up)) {
		n = n >= most ? 1 : static_cast<std::uint16_t>(n + 1);
	} else if (input::has(pressed, Action::Down)) {
		n = n <= 1 ? most : static_cast<std::uint16_t>(n - 1);
	} else if (input::has(pressed, Action::Right)) {
		n = static_cast<std::uint16_t>(std::min<std::uint32_t>(most, n + 10u));
	} else if (input::has(pressed, Action::Left)) {
		n = n > 10 ? static_cast<std::uint16_t>(n - 10) : 1;
	}
	if (n != before) {
		screen.sounds.push_back(kShopMoveSound);
	}
}

// YES/NO: Up and Down change it. Returns YES or NO once chosen; Cancel is NO.
std::optional<bool> yesNoKeys(ShopScreen &screen, const input::Actions &pressed) {
	if (input::has(pressed, Action::Up) || input::has(pressed, Action::Down)) {
		screen.yesNo ^= 1;
	}
	if (input::has(pressed, Action::Confirm) || input::has(pressed, Action::Cancel)) {
		screen.sounds.push_back(kShopChoiceSound);
		return input::has(pressed, Action::Confirm) && screen.yesNo == 0;
	}
	return std::nullopt;
}

std::uint16_t held(const ShopFacts &facts, std::uint16_t item) {
	if (facts.bag == nullptr) {
		return 0;
	}
	auto n = sim::bag::count(*facts.bag, facts.pockets, item);
	return n ? *n : 0;
}

}  // namespace

ShopScreen openShopScreen(std::vector<std::uint16_t> stock) {
	ShopScreen screen;
	screen.stock = std::move(stock);
	return screen;
}

ShopScreen openGoodsScreen(GoodsKind kind, std::vector<std::uint16_t> stock, std::vector<GoodsRow> rows) {
	ShopScreen screen;
	screen.stock = std::move(stock);
	screen.goods = kind;
	screen.rows = std::move(rows);
	screen.rows.resize(screen.stock.size());
	screen.line = menuLine(screen);
	return screen;
}

std::optional<ShopDeal> stepShopScreen(ShopScreen &screen, const ShopFacts &facts, const input::Actions &pressed) {
	screen.sounds.clear();
	const bool confirm = input::has(pressed, Action::Confirm), cancel = input::has(pressed, Action::Cancel);
	const bool up = input::has(pressed, Action::Up), down = input::has(pressed, Action::Down);
	switch (screen.stage) {
	case ShopStage::Closed:
		break;
	case ShopStage::Told:
		if (confirm || cancel) {
			const std::uint8_t pages = facts.pages && screen.line ? facts.pages(*screen.line) : 1;
			if (screen.line && screen.line->page + 1 < pages) {
				++screen.line->page;
			} else if (screen.next) {
				screen.line = std::exchange(screen.next, std::nullopt);
			} else {
				screen.stage = screen.after;
				screen.line = screen.after == ShopStage::Menu ? menuLine(screen) : std::nullopt;
				screen.closed = screen.after == ShopStage::Closed;
			}
		}
		break;
	case ShopStage::Menu:
		if (up != down && (up ? screen.menu > 0 : screen.menu < menuLast(screen))) {
			screen.menu = static_cast<std::uint8_t>(up ? screen.menu - 1 : screen.menu + 1);
			screen.sounds.push_back(kShopMoveSound);
		}
		if (confirm || cancel) {
			screen.sounds.push_back(kShopChoiceSound);
			const std::uint8_t chosen = cancel ? menuLast(screen) : screen.menu;
			screen.line.reset();
			if (chosen == 0) {
				screen.stage = ShopStage::List;
			} else if (sells(screen, GoodsKind::Points)) {
				tell(screen, {kMartBank, kPointsBye}, ShopStage::Closed);
			} else if (chosen == 1 && !screen.goods && facts.bag != nullptr) {
				screen.pockets = openPocketScreen(screen.pocketMemory, *facts.bag);
				screen.stage = ShopStage::Selling;
			} else {
				tell(screen, {kMartBank, kMartBye}, ShopStage::Closed);
			}
		}
		break;
	case ShopStage::List: {
		const std::size_t length = shopListLength(screen);
		PocketPlace &place = screen.place;
		const std::size_t index = pocketIndex(place);
		if (up != down) {
			const PocketPlace before = place;
			if (down && index + 1 < length) {
				if (place.row < kShopRowsShown - 1 - kShopMargin || std::size_t{place.scroll} + kShopRowsShown >= length) {
					++place.row;
				} else {
					++place.scroll;
				}
			} else if (up && index > 0) {
				if (place.row > kShopMargin || place.scroll == 0) {
					--place.row;
				} else {
					--place.scroll;
				}
			}
			if (place != before) {
				screen.sounds.push_back(kShopMoveSound);
			}
		}
		if (cancel || (confirm && index + 1 == length)) {
			screen.sounds.push_back(kShopChoiceSound);
			toMenu(screen);
		} else if (confirm) {
			screen.sounds.push_back(kShopChoiceSound);
			screen.item = screen.stock[index];
			screen.unit = screen.goods ? screen.rows[index].price
						  : screen.item < facts.prices.size() ? facts.prices[screen.item]
															  : 0;
			screen.count = 1;
			if (screen.unit == 0 || facts.money < screen.unit) {
				tell(screen, {kMartBank, sells(screen, GoodsKind::Points) ? kPointsPoor : kMartPoor}, ShopStage::List);
			} else if (sells(screen, GoodsKind::Goods)) {
				// Goods are bought one at a time: straight to the total (shop-screen.md, Shops of goods).
				screen.yesNo = 0;
				screen.line = ShopLine{kMartBank, kMartTotal};
				screen.stage = ShopStage::Confirm;
			} else {
				screen.most = static_cast<std::uint16_t>(std::min<std::uint32_t>(kShopMost, facts.money / screen.unit));
				screen.line = ShopLine{kMartBank, sells(screen, GoodsKind::Points) ? kPointsHowMany : kMartHowMany};
				screen.stage = ShopStage::Count;
			}
		}
		break;
	}
	case ShopStage::Count:
	case ShopStage::SellCount: {
		const bool buying = screen.stage == ShopStage::Count;
		if (cancel) {
			screen.sounds.push_back(kShopChoiceSound);
			screen.stage = buying ? ShopStage::List : ShopStage::Selling;
			screen.line.reset();
		} else if (confirm) {
			screen.sounds.push_back(kShopChoiceSound);
			// The bag's room before the total; seals' room is the deal's.
			const bool bagged = buying && facts.bag != nullptr && !sells(screen, GoodsKind::Seals);
			auto room = bagged ? sim::bag::room(*facts.bag, facts.pockets, screen.item, screen.count)
							   : rom::Result<bool>(true);
			if (!room || !*room) {
				screen.count = 1;
				tell(screen, {kMartBank, kMartNoRoom}, ShopStage::List);
			} else {
				screen.yesNo = 0;
				screen.line = !buying ? ShopLine{kSellBank, kSellOffer}
							  : sells(screen, GoodsKind::Points) ? ShopLine{kMartBank, kPointsTotal}
																 : ShopLine{kMartBank, kMartTotal};
				screen.stage = buying ? ShopStage::Confirm : ShopStage::SellConfirm;
			}
		} else {
			countKeys(screen, pressed);
		}
		break;
	}
	case ShopStage::Confirm:
	case ShopStage::SellConfirm: {
		const bool buying = screen.stage == ShopStage::Confirm;
		if (auto yes = yesNoKeys(screen, pressed)) {
			if (*yes) {
				const ShopDeal deal{buying ? ShopDeal::Kind::Buy : ShopDeal::Kind::Sell, screen.item, screen.count,
									screen.unit * screen.count};
				screen.dealt = deal;
				screen.stage = buying ? ShopStage::List : ShopStage::Selling;
				return deal;
			}
			screen.stage = buying ? ShopStage::List : ShopStage::Selling;
			screen.line.reset();
		}
		break;
	}
	case ShopStage::Selling: {
		const std::optional<std::uint16_t> chosen = stepPocketScreen(*screen.pockets, *facts.bag, pressed);
		screen.sounds.insert(screen.sounds.end(), screen.pockets->sounds.begin(), screen.pockets->sounds.end());
		if (screen.pockets->closed) {
			screen.pocketMemory = screen.pockets->at;
			screen.pockets.reset();
			toMenu(screen);
		} else if (chosen) {
			screen.pockets->closed = false;
			screen.item = *chosen;
			const std::uint32_t price = screen.item < facts.prices.size() ? facts.prices[screen.item] : 0;
			screen.unit = price / 2;
			const std::uint16_t n = held(facts, screen.item);
			if (price == 0 || n == 0) {
				tell(screen, {kSellBank, kSellRefused}, ShopStage::Selling);
			} else if (n == 1) {
				screen.count = 1;
				screen.yesNo = 0;
				screen.line = ShopLine{kSellBank, kSellOffer};
				screen.stage = ShopStage::SellConfirm;
			} else {
				screen.count = 1;
				screen.most = std::min(n, kShopMost);
				screen.line = ShopLine{kSellBank, kSellHowMany};
				screen.stage = ShopStage::SellCount;
			}
		}
		break;
	}
	}
	return std::nullopt;
}

void shopDealt(ShopScreen &screen, const ShopDeal &deal, bool made, bool bonus) {
	const bool buying = deal.kind == ShopDeal::Kind::Buy;
	screen.bonus = made && bonus;
	const std::uint16_t full = sells(screen, GoodsKind::Goods) ? kGoodsFull
							   : sells(screen, GoodsKind::Seals) ? kSealsFull
																 : kMartNoRoom;
	if (!made) {
		screen.count = 1;
		tell(screen, buying ? ShopLine{kMartBank, full} : ShopLine{kSellBank, kSellRefused},
			 buying ? ShopStage::List : ShopStage::Selling);
		return;
	}
	screen.sounds.push_back(kShopRegisterSound);
	if (buying) {
		const std::uint16_t thanks = sells(screen, GoodsKind::Goods) ? kGoodsSent
									 : sells(screen, GoodsKind::Seals) ? kSealPlaced
																	   : kMartThanks;
		tell(screen, {kMartBank, thanks}, ShopStage::List,
			 screen.bonus ? std::optional(ShopLine{kMartBank, kMartBonus}) : std::nullopt);
	} else {
		tell(screen, {kSellBank, kSellDone}, ShopStage::Selling);
	}
}

namespace {

constexpr char kShopArchive[] = "graphic/shop_gra.narc";

template <class T>
Result<T> shopMember(const fs::Tree &tree, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(kShopArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(rom::Error{bytes.error().message});
	if (!out) {
		return std::unexpected(rom::Error{std::string(kShopArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

Result<std::vector<formats::Message>> shopBank(const fs::Tree &tree, std::uint16_t n, std::size_t glyphs, std::size_t needed) {
	auto file = tree.member("msgdata/pl_msg.narc", n);
	auto bank = file ? formats::readBank(*file, glyphs) : std::unexpected(rom::Error{file.error().message});
	if (bank && bank->size() < needed) {
		return std::unexpected(rom::Error{"message bank " + std::to_string(n) + ": fewer than " + std::to_string(needed) + " entries"});
	}
	return bank;
}

Result<PocketArt::Sprite> shopSprite(const fs::Tree &tree, std::size_t cells, std::size_t tiles) {
	auto c = shopMember<formats::g2d::Cells>(tree, cells, formats::g2d::readCells);
	auto t = shopMember<formats::g2d::Tiles>(tree, tiles, formats::g2d::readTiles);
	if (!c || !t) {
		return std::unexpected(!c ? c.error() : t.error());
	}
	if (c->cells.empty()) {
		return std::unexpected(rom::Error{std::string(kShopArchive) + " member " + std::to_string(cells) + ": no cells"});
	}
	return PocketArt::Sprite{std::move(*c), std::move(*t)};
}

std::vector<std::uint16_t> digits(std::uint32_t n, std::size_t width = 0, std::uint16_t pad = 0x121) {
	std::vector<std::uint16_t> out;
	do {
		out.insert(out.begin(), static_cast<std::uint16_t>(0x121 + n % 10));
		n /= 10;
	} while (n != 0);
	while (out.size() < width) {
		out.insert(out.begin(), pad);
	}
	return out;
}

// A one-line message's letters, its buffer commands (group 0x01) filled from `buffers`.
std::vector<std::uint16_t> lineCodes(const formats::Message &message, const MessageBuffers &buffers) {
	std::vector<std::uint16_t> out;
	for (const formats::Token &t : message.tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.push_back(t.code);
		} else if (t.kind == formats::Token::Kind::Command && t.code >> 8 == 0x01 && !t.params.empty() &&
				   t.params[0] < buffers.size()) {
			out.insert(out.end(), buffers[t.params[0]].begin(), buffers[t.params[0]].end());
		}
	}
	return out;
}

void paste(render::Picture &out, const render::Picture &in, std::int64_t x0, std::int64_t y0) {
	for (std::uint32_t y = 0; y < in.extent.height; ++y) {
		for (std::uint32_t x = 0; x < in.extent.width; ++x) {
			const std::size_t i = (std::size_t{y} * in.extent.width + x) * 4;
			const std::int64_t ox = x0 + x, oy = y0 + y;
			if (in.rgba[i + 3] == 0 || ox < 0 || oy < 0 || ox >= out.extent.width || oy >= out.extent.height) {
				continue;
			}
			std::copy_n(in.rgba.begin() + static_cast<std::ptrdiff_t>(i), 4,
						out.rgba.begin() + static_cast<std::ptrdiff_t>((static_cast<std::size_t>(oy) * out.extent.width + static_cast<std::size_t>(ox)) * 4));
		}
	}
}

std::vector<std::uint16_t> entryCodes(const std::vector<formats::Message> &bank, std::uint16_t entry, const MessageBuffers &buffers = {}) {
	return entry < bank.size() ? lineCodes(bank[entry], buffers) : std::vector<std::uint16_t>{};
}

std::vector<std::uint16_t> nameOf(const ShopArt &art, std::uint16_t item) {
	return item < art.pockets.names.size() ? characters(art.pockets.names[item]) : std::vector<std::uint16_t>{};
}

// The banks a shop of goods names and describes its rows from; none for items, which the bag's art names.
std::pair<const std::vector<formats::Message> *, const std::vector<formats::Message> *> goodsBanks(const ShopArt &art,
																									 const ShopScreen &screen) {
	if (screen.goods == sim::mart::GoodsKind::Goods) {
		return {&art.goodsNames, &art.goodsNames};
	}
	if (screen.goods == sim::mart::GoodsKind::Seals) {
		return {&art.sealNames, &art.sealDescriptions};
	}
	return {nullptr, nullptr};
}

// The name of the list's row `index`, or of the screen's item when none is given.
std::vector<std::uint16_t> rowName(const ShopArt &art, const ShopScreen &screen, std::size_t index) {
	const auto [names, descriptions] = goodsBanks(art, screen);
	if (names != nullptr && index < screen.rows.size() && screen.rows[index].name < names->size()) {
		return characters((*names)[screen.rows[index].name]);
	}
	return index < screen.stock.size() ? nameOf(art, screen.stock[index]) : std::vector<std::uint16_t>{};
}

// The row of the screen's item: the cursor's in the list.
std::size_t itemRow(const ShopScreen &screen) {
	const std::size_t index = pocketIndex(screen.place);
	return index < screen.stock.size() && screen.stock[index] == screen.item
			   ? index
			   : static_cast<std::size_t>(std::ranges::find(screen.stock, screen.item) - screen.stock.begin());
}

}  // namespace

Result<ShopArt> readShopArt(const fs::Tree &tree) {
	auto tiles = shopMember<formats::g2d::Tiles>(tree, 0, formats::g2d::readTiles);
	auto colors = shopMember<formats::g2d::Palettes>(tree, 1, formats::g2d::readPalettes);
	auto screen = shopMember<formats::g2d::Screen>(tree, 2, formats::g2d::readScreen);
	auto spriteColors = shopMember<formats::g2d::Palettes>(tree, 10, formats::g2d::readPalettes);
	auto cursor = shopSprite(tree, 8, 7);
	auto arrows = shopSprite(tree, 5, 4);
	if (!tiles || !colors || !screen || !spriteColors || !cursor || !arrows) {
		return std::unexpected(!tiles ? tiles.error() : !colors ? colors.error() : !screen ? screen.error()
							   : !spriteColors ? spriteColors.error() : !cursor ? cursor.error() : arrows.error());
	}
	if (colors->colors.size() < 16) {
		return std::unexpected(rom::Error{std::string(kShopArchive) + " member 1: fewer than 16 colours"});
	}
	std::vector<std::uint16_t> all(16 * 16, 0);
	std::copy_n(colors->colors.begin(), 16, all.begin());
	auto menu = readMenuArt(tree);
	auto box = menu ? readMessageArt(tree) : std::unexpected(menu.error());
	auto pockets = box ? readPocketArt(tree) : std::unexpected(box.error());
	if (!pockets) {
		return std::unexpected(pockets.error());
	}
	const std::size_t glyphs = pockets->font.glyphs.size();
	auto mart = shopBank(tree, kMartBank, glyphs, std::size_t{kMartSum} + 1);
	auto sell = shopBank(tree, kSellBank, glyphs, std::size_t{kSellDone} + 5);
	auto yesNo = shopBank(tree, kYesNoBank, glyphs, std::size_t{kNoEntry} + 1);
	if (!mart || !sell || !yesNo) {
		return std::unexpected(!mart ? mart.error() : !sell ? sell.error() : yesNo.error());
	}
	auto goodsScreen = shopMember<formats::g2d::Screen>(tree, 3, formats::g2d::readScreen);
	auto goodsNames = shopBank(tree, kGoodsBank, glyphs, std::size_t{kGoodsDescriptions} * 2);
	auto sealNames = shopBank(tree, sim::mart::kSealNames, glyphs, 1);
	auto sealDescriptions = shopBank(tree, sim::mart::kSealDescriptions, glyphs, 1);
	if (!goodsScreen || !goodsNames || !sealNames || !sealDescriptions) {
		return std::unexpected(!goodsScreen ? goodsScreen.error() : !goodsNames ? goodsNames.error()
							   : !sealNames ? sealNames.error() : sealDescriptions.error());
	}
	return ShopArt{std::move(*tiles), std::move(all), std::move(*screen), std::move(*cursor), std::move(*arrows),
				   std::move(*spriteColors), std::move(*menu), std::move(*box), std::move(*mart), std::move(*sell),
				   std::move(*yesNo), std::move(*pockets), std::move(*goodsScreen), std::move(*goodsNames),
				   std::move(*sealNames), std::move(*sealDescriptions)};
}

Result<std::vector<std::uint16_t>> readItemPrices(const fs::Tree &tree) {
	const rom::Image &image = tree.image();
	const auto &arm9 = image.header().arm9;
	if (std::size_t{arm9.romOffset} + arm9.size > image.bytes().size()) {
		return std::unexpected(rom::Error{"the item prices: the ARM9 code lies outside the ROM"});
	}
	auto items = tree.archive("itemtool/itemdata/pl_item_data.narc");
	auto table = items ? formats::item::readTable(image.bytes().subspan(arm9.romOffset, arm9.size), items->size())
					   : std::unexpected(items.error());
	if (!table) {
		return std::unexpected(rom::Error{"the item prices: " + table.error().message});
	}
	std::vector<std::uint16_t> out;
	for (const std::uint16_t record : *table) {
		auto bytes = items->member(record);
		auto item = bytes ? formats::item::readItem(*bytes) : std::unexpected(bytes.error());
		if (!item) {
			return std::unexpected(rom::Error{"item record " + std::to_string(record) + ": " + item.error().message});
		}
		out.push_back(item->price);
	}
	return out;
}

std::optional<std::uint16_t> shopShownItem(const ShopScreen &screen, const sim::bag::Bag &bag) {
	if (screen.pockets) {
		return shownItem(bag, *screen.pockets);
	}
	const std::size_t index = pocketIndex(screen.place);
	return index < screen.stock.size() ? std::optional(screen.stock[index]) : std::nullopt;
}

render::Picture shopPicture(const ShopArt &art, const ShopScreen &screen, const ShopShown &shown, const ItemIcon *icon) {
	const bool selling = screen.pockets.has_value();
	render::Picture out{{256, 192}, std::vector<std::uint8_t>(std::size_t{256} * 192 * 4, 0)};
	const formats::Font &font = art.pockets.font;
	const std::uint16_t ink = art.menu.windowColors[1], shadow = art.menu.windowColors[2];
	const std::uint16_t zero = 0x121;
	const std::int64_t digitWidth = lettersWidth(font, std::span(&zero, 1));
	// A number in a field `width` digits wide ending at `right`, the entry's letters before it.
	const auto amount = [&](const std::vector<formats::Message> &bank, std::uint16_t entry, std::uint32_t n,
							std::size_t width, std::int64_t right, std::int64_t y) {
		const std::vector<std::uint16_t> number = digits(n);
		if (&bank == &art.mart && (entry == kPointsHeld || entry == kPointsPrice || entry == kPointsSum)) {
			// "{n} BP": the number first, the whole ending at `right`.
			MessageBuffers b;
			b[0] = number;
			const std::vector<std::uint16_t> codes = entryCodes(bank, entry, b);
			writeLetters(out, font, codes, right - lettersWidth(font, codes), y, ink, shadow);
			return;
		}
		const std::vector<std::uint16_t> lead = entryCodes(bank, entry, {});
		const std::int64_t room =
			lettersWidth(font, number) + static_cast<std::int64_t>(width > number.size() ? width - number.size() : 0) * digitWidth;
		writeLetters(out, font, lead, right - room - lettersWidth(font, lead), y, ink, shadow);
		writeLetters(out, font, number, right - lettersWidth(font, number), y, ink, shadow);
	};
	const auto window = [&](std::uint32_t tx, std::uint32_t ty, std::uint32_t w, std::uint32_t h) {
		paste(out, menuWindow(art.menu, w, h), 8 * std::int64_t{tx} - 8, 8 * std::int64_t{ty} - 8);
	};
	const bool points = screen.goods == sim::mart::GoodsKind::Points;
	const auto [goodsNames, goodsDescriptions] = goodsBanks(art, screen);
	const bool listed = screen.stage == ShopStage::List || screen.stage == ShopStage::Count ||
						screen.stage == ShopStage::Confirm || (screen.stage == ShopStage::Told && screen.after == ShopStage::List);
	if (selling && screen.pockets) {
		out = pocketPicture(art.pockets, shown.bag != nullptr ? *shown.bag : sim::bag::Bag{}, *screen.pockets, icon);
	} else if (points && (screen.stage == ShopStage::Menu || (screen.stage == ShopStage::Told && !listed))) {
		// The Battle Points' YES and NO, where the mart's YES/NO goes.
		window(23, 13, 7, 4);
		writeLetters(out, font, entryCodes(art.mart, kPointsYes), 192, 104, ink, shadow);
		writeLetters(out, font, entryCodes(art.mart, kPointsNo), 192, 120, ink, shadow);
		if (screen.stage == ShopStage::Menu) {
			const std::uint16_t arrow = kMenuCursor;
			writeLetters(out, font, std::span(&arrow, 1), 184, 104 + 16 * screen.menu, ink, shadow);
		}
	} else if (screen.stage == ShopStage::Menu || (screen.stage == ShopStage::Told && !listed)) {
		// The mart's BUY, SELL and SEE YA!; a shop of goods has no SELL.
		const std::vector<std::uint16_t> entries = screen.goods ? std::vector<std::uint16_t>{kMartBuy, kMartLeave}
																: std::vector<std::uint16_t>{kMartBuy, kMartSell, kMartLeave};
		window(1, 1, kShopMenuColumns, static_cast<std::uint32_t>(2 * entries.size()));
		for (std::size_t k = 0; k < entries.size(); ++k) {
			writeLetters(out, font, entryCodes(art.mart, entries[k]), 16, 8 + 16 * static_cast<std::int64_t>(k), ink, shadow);
		}
		if (screen.stage == ShopStage::Menu) {
			const std::uint16_t arrow = kMenuCursor;
			writeLetters(out, font, std::span(&arrow, 1), 8, 8 + 16 * screen.menu, ink, shadow);
		}
	} else if (listed) {
		drawLayer(out, goodsNames != nullptr ? art.goodsScreen : art.screen, art.tiles, art.colors);
		for (std::uint8_t r = 0; r < kShopRowsShown; ++r) {
			const std::size_t index = std::size_t{screen.place.scroll} + r;
			const std::int64_t y = 16 + 16 * r;
			if (index < screen.stock.size()) {
				const std::uint16_t item = screen.stock[index];
				writeLetters(out, font, rowName(art, screen, index), 96, y, ink, shadow);
				const std::uint32_t price = screen.goods ? screen.rows[index].price
											: shown.prices.size() > item ? shown.prices[item]
																		 : 0;
				amount(art.mart, points ? kPointsPrice : kMartPrice, price, 4, 248, y);
			} else if (index == screen.stock.size()) {
				// Its row is cleared to the window's colour, unlike the items' (shop-screen.md, The picture).
				for (std::int64_t py = y; py < y + 16; ++py) {
					for (std::int64_t px = 96; px < 96 + 19 * 8; ++px) {
						putPixel15(out, px, py, art.menu.windowColors[15]);
					}
				}
				writeLetters(out, font, entryCodes(art.mart, kMartCancel), 96, y, ink, shadow);
			}
		}
		if (screen.stage == ShopStage::List || screen.stage == ShopStage::Told) {
			if (screen.stage == ShopStage::List) {
				drawCellAt(out, art.cursor.cells, 0, art.cursor.tiles, art.spriteColors, 172, 16 * screen.place.row + 24);
			}
			const std::optional<std::uint16_t> item = shopShownItem(screen, {});
			const std::size_t index = pocketIndex(screen.place);
			// Goods' and seals' descriptions from their banks, at the box's left, with no icon.
			const bool described = goodsDescriptions != nullptr && index < screen.rows.size() &&
								   screen.rows[index].description < goodsDescriptions->size();
			const formats::Message *description =
				goodsDescriptions != nullptr ? (described ? &(*goodsDescriptions)[screen.rows[index].description] : nullptr)
				: item && *item < art.pockets.descriptions.size() ? &art.pockets.descriptions[*item]
																  : nullptr;
			const std::int64_t left = goodsDescriptions != nullptr ? 8 : 40;
			std::int64_t line = 0;
			if (description != nullptr) {
				std::vector<std::uint16_t> codes;
				for (const formats::Token &t : description->tokens) {
					if (t.kind == formats::Token::Kind::Character) {
						codes.push_back(t.code);
					} else if (t.kind == formats::Token::Kind::Layout && t.code == formats::text::newline) {
						writeLetters(out, font, codes, left, 144 + 16 * line++, 0x7FFF, 0x0000);
						codes.clear();
					}
				}
				writeLetters(out, font, codes, left, 144 + 16 * line, 0x7FFF, 0x0000);
			}
			if (icon != nullptr && goodsDescriptions == nullptr) {
				drawCellAt(out, art.pockets.itemCells, 0, icon->tiles, icon->colors, 22, 172);
			}
		} else {
			formats::g2d::Palettes held = art.spriteColors;
			if (held.colors.size() >= 32) {
				std::copy_n(held.colors.begin() + 16, 16, held.colors.begin());
			}
			drawCellAt(out, art.cursor.cells, 0, art.cursor.tiles, held, 172, 16 * screen.place.row + 24);
		}
		const bool scrolling = screen.stage == ShopStage::List;
		if (scrolling && screen.place.scroll > 0) {
			drawCellAt(out, art.arrows.cells, 0, art.arrows.tiles, art.spriteColors, 177, 6);
		}
		if (scrolling && std::size_t{screen.place.scroll} + kShopRowsShown < shopListLength(screen)) {
			drawCellAt(out, art.arrows.cells, art.arrows.cells.cells.size() - 1, art.arrows.tiles, art.spriteColors, 177, 133);
		}
	}
	if (points && listed) {
		// The points in one line, "100 BP", right in the window.
		window(1, 1, 9, 2);
		amount(art.mart, kPointsHeld, shown.money, 4, 80, 8);
	} else if (listed || selling) {
		window(1, 1, 9, 4);
		writeLetters(out, font, entryCodes(selling ? art.sell : art.mart, selling ? kSellMoney : kMartMoney), 8, 8, ink, shadow);
		amount(selling ? art.sell : art.mart, selling ? kSellFunds : kMartFunds, shown.money, 6, 80, 24);
	}
	if (screen.stage == ShopStage::Count || screen.stage == ShopStage::SellCount) {
		const bool buying = screen.stage == ShopStage::Count;
		if (buying) {
			window(1, 15, 14, 2);
			MessageBuffers b;
			const auto lead = entryCodes(art.mart, kMartInBag, {});
			amount(art.mart, kMartInBag, shown.inBag, 3, 8 + lettersWidth(font, lead) + 3 * digitWidth, 120);
		}
		window(19, 13, 12, 4);
		MessageBuffers b;
		b[0] = digits(screen.count, 2);
		writeLetters(out, font, entryCodes(buying ? art.mart : art.sell, buying ? kMartTimes : kSellTimes, b), 152, 112, ink, shadow);
		amount(buying ? art.mart : art.sell, !buying ? kSellSum : points ? kPointsSum : kMartSum, screen.unit * screen.count,
			   6, 248, 112);
		drawCellAt(out, art.arrows.cells, 0, art.arrows.tiles, art.spriteColors, 162, 108);
		drawCellAt(out, art.arrows.cells, art.arrows.cells.cells.size() - 1, art.arrows.tiles, art.spriteColors, 162, 132);
	}
	if (screen.stage == ShopStage::Confirm || screen.stage == ShopStage::SellConfirm) {
		window(23, 13, 7, 4);
		const std::uint16_t arrow = kMenuCursor;
		writeLetters(out, font, entryCodes(art.yesNo, kYesEntry), 192, 104, ink, shadow);
		writeLetters(out, font, entryCodes(art.yesNo, kNoEntry), 192, 120, ink, shadow);
		writeLetters(out, font, std::span(&arrow, 1), 184, 104 + 16 * screen.yesNo, ink, shadow);
	}
	if (screen.line) {
		const std::vector<formats::Message> &bank = screen.line->bank == kSellBank ? art.sell : art.mart;
		if (screen.line->entry < bank.size()) {
			MessageBuffers b;
			const std::uint16_t count = screen.dealt && screen.stage == ShopStage::Told ? screen.dealt->count : screen.count;
			b[0] = screen.goods ? rowName(art, screen, itemRow(screen)) : nameOf(art, screen.item);
			b[1] = digits(count);
			b[2] = digits(screen.unit * count);
			if (screen.line->bank == kSellBank) {
				b[0] = nameOf(art, screen.item);
				b[1] = digits(screen.unit * count);
			}
			if (screen.line->bank == kMartBank && screen.line->entry == kPointsTotal) {
				// "{name} will be {points} BP for {count}."
				b[2] = digits(screen.unit * count);
			}
			if (screen.line->bank == kMartBank && screen.line->entry == kMartThanks) {
				const std::uint8_t pocket = screen.item < shown.pocketOf.size() ? shown.pocketOf[screen.item] : 0;
				b[1] = pocket < art.pockets.pockets.size() ? characters(art.pockets.pockets[pocket]) : std::vector<std::uint16_t>{};
			}
			paste(out, messagePicture(bank[screen.line->entry], screen.line->page, font, art.box, b), 0, 144);
		}
	}
	return out;
}

Result<ShopPlay> ShopPlay::create(const fs::Tree &tree) {
	auto art = readShopArt(tree);
	if (!art) {
		return std::unexpected(art.error());
	}
	return ShopPlay(tree, std::move(*art));
}

ShopFacts ShopPlay::facts(const Game &game) const {
	ShopFacts f;
	f.money = screen_ && screen_->goods ? game.goodsFunds() : game.wild().money;
	f.bag = &game.wild().bag;
	f.prices = game.prices();
	f.pockets = game.itemPockets();
	f.pages = [this](const ShopLine &line) -> std::uint8_t {
		const auto &bank = line.bank == kSellBank ? art_.sell : art_.mart;
		return line.entry < bank.size() ? static_cast<std::uint8_t>(pagesOf(bank[line.entry])) : 1;
	};
	return f;
}

Result<bool> ShopPlay::step(Game &game, const input::Actions &pressed) {
	sounds_.clear();
	const bool goods = game.scripts().goodsShop.has_value();
	if ((!game.scripts().shop && !goods) || game.battle()) {
		screen_.reset();
		return false;
	}
	if (!screen_ && goods) {
		auto stock = game.goodsStock();
		if (!stock) {
			game.closeGoodsShop();
			return std::unexpected(rom::Error{"the shop of goods: " + stock.error().message});
		}
		screen_ = openGoodsScreen(stock->kind, std::move(stock->numbers), std::move(stock->rows));
		drawn_ = false;
	} else if (!screen_) {
		auto stock = game.shopStock();
		if (!stock) {
			game.closeShop();
			return std::unexpected(rom::Error{"the mart: " + stock.error().message});
		}
		screen_ = openShopScreen(std::move(*stock));
		screen_->pocketMemory = pocketMemory_;
		drawn_ = false;
	}
	ShopScreen &screen = *screen_;
	const std::optional<ShopDeal> deal = stepShopScreen(screen, facts(game), pressed);
	if (pressed.any() || deal) {
		drawn_ = false;
	}
	if (deal && screen.goods) {
		auto bought = game.buyGoods(deal->item, deal->count);
		if (!bought) {
			game.closeGoodsShop();
			screen_.reset();
			return std::unexpected(rom::Error{"the shop of goods: " + bought.error().message});
		}
		shopDealt(screen, *deal, *bought == sim::mart::GoodsRefusal::None, false);
	} else if (deal) {
		if (deal->kind == ShopDeal::Kind::Buy) {
			auto bought = game.buy(deal->item, deal->count);
			shopDealt(screen, *deal, bought.has_value(), bought.value_or(false));
		} else {
			auto sold = game.sell(deal->item, deal->count);
			shopDealt(screen, *deal, sold.has_value(), false);
		}
	}
	sounds_ = screen.sounds;
	if (!screen.goods) {
		pocketMemory_ = screen.pocketMemory;
	}
	if (screen.closed) {
		screen.goods ? game.closeGoodsShop() : game.closeShop();
		screen_.reset();
	}
	return true;
}

Result<std::span<const PlayDrawing::Overlay>> ShopPlay::overlays(render::Renderer &renderer, const Game &game) {
	overlays_.clear();
	if (!screen_) {
		return std::span<const PlayDrawing::Overlay>(overlays_);
	}
	if (!drawn_ || !texture_) {
		const sim::bag::Bag &bag = game.wild().bag;
		// Goods and seals have no icon; the Battle Points' items do.
		const bool iconless = screen_->goods && screen_->goods != sim::mart::GoodsKind::Points;
		const std::optional<std::uint16_t> item = iconless ? std::nullopt : shopShownItem(*screen_, bag);
		auto icon = icons_.find(item);
		if (icon == icons_.end()) {
			auto read = readItemIcon(*tree_, art_.pockets, item);
			icon = icons_.emplace(item, read ? std::optional<ItemIcon>(std::move(*read)) : std::nullopt).first;
		}
		const auto held = sim::bag::count(bag, game.itemPockets(), screen_->item);
		const ShopShown shown{screen_->goods ? game.goodsFunds() : game.wild().money, held ? *held : std::uint16_t{0}, &bag,
							  game.prices(), game.itemPockets()};
		auto made = renderer.makeTexture(shopPicture(art_, *screen_, shown, icon->second ? &*icon->second : nullptr),
										 {render::Filter::Nearest, true});
		if (!made) {
			return std::unexpected(rom::Error{"the mart's picture: " + made.error().message});
		}
		if (texture_) {
			leaving_.push_back(std::move(texture_));
		}
		texture_ = std::make_shared<const render::Texture>(std::move(*made));
		drawn_ = true;
	}
	overlays_.push_back({{0, 0}, {256, 192}, texture_.get()});
	return std::span<const PlayDrawing::Overlay>(overlays_);
}

void ShopPlay::pictureEnded() { gone_ = std::exchange(leaving_, {}); }

void ShopPlay::forget() {
	texture_.reset();
	drawn_ = false;
	leaving_.clear();
	gone_.clear();
	overlays_.clear();
}

}  // namespace pt::apps
