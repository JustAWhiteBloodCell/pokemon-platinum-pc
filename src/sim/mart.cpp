#include "sim/mart.h"

#include <algorithm>
#include <format>
#include <optional>

namespace pt::sim::mart {

namespace {

using rom::Error;

Result<std::uint32_t> priceOf(std::span<const std::uint16_t> prices, std::uint16_t item) {
	if (item >= prices.size()) {
		return std::unexpected(Error{std::format("mart: item {} has no price", item)});
	}
	if (prices[item] == 0) {
		return std::unexpected(Error{std::format("mart: item {} is not sold or bought", item)});
	}
	return prices[item];
}

}  // namespace

Result<bool> buy(bag::Bag &bag, std::uint32_t &money, std::span<const std::uint16_t> prices,
				 std::span<const std::uint8_t> pockets, std::uint16_t item, std::uint16_t n) {
	auto price = priceOf(prices, item);
	if (!price) {
		return std::unexpected(price.error());
	}
	const std::uint32_t total = *price * n;
	if (n == 0 || total > money) {
		return std::unexpected(Error{std::format("mart: {} of item {} cost {}, the money is {}", n, item, total, money)});
	}
	bag::Bag next = bag;
	if (auto added = bag::add(next, pockets, item, n); !added) {
		return std::unexpected(added.error());
	}
	bool bonus = false;
	if (item == pokeBall && n >= premierFrom) {
		bonus = bag::add(next, pockets, premierBall, 1).has_value();
	}
	bag = std::move(next);
	money -= total;
	return bonus;
}

Result<std::uint32_t> sell(bag::Bag &bag, std::uint32_t &money, std::span<const std::uint16_t> prices,
						   std::span<const std::uint8_t> pockets, std::uint16_t item, std::uint16_t n) {
	auto price = priceOf(prices, item);
	if (!price) {
		return std::unexpected(price.error());
	}
	bag::Bag next = bag;
	if (auto taken = bag::take(next, pockets, item, n); !taken || n == 0) {
		return std::unexpected(taken ? Error{"mart: nothing to sell"} : taken.error());
	}
	const std::uint32_t paid = *price / 2 * n;
	bag = std::move(next);
	money = std::min(moneyLimit, money + paid);
	return paid;
}

namespace {

std::uint16_t u16(rom::Bytes b, std::size_t at) { return static_cast<std::uint16_t>(b[at] | b[at + 1] << 8); }
std::uint32_t u32(rom::Bytes b, std::size_t at) {
	return static_cast<std::uint32_t>(u16(b, at)) | static_cast<std::uint32_t>(u16(b, at + 2)) << 16;
}

// The offset of `address` in code loaded at `ram`, with `n` bytes there; none outside it.
std::optional<std::size_t> within(rom::Bytes code, std::uint32_t ram, std::uint32_t address, std::size_t n) {
	if (address < ram || address - ram > code.size() || code.size() - (address - ram) < n) {
		return std::nullopt;
	}
	return address - ram;
}

// `count` lists from the word table at `table`.
Result<std::vector<std::vector<std::uint16_t>>> listsAt(rom::Bytes code, std::uint32_t ram, std::uint32_t table,
														  std::size_t count) {
	std::vector<std::vector<std::uint16_t>> out;
	const auto words = within(code, ram, table, 4 * count);
	if (!words) {
		return std::unexpected(Error{std::format("goods: the list table 0x{:08X} is outside the code", table)});
	}
	for (std::size_t i = 0; i < count; ++i) {
		const std::uint32_t at = u32(code, *words + 4 * i);
		std::vector<std::uint16_t> list;
		for (std::size_t k = 0;; ++k) {
			const auto here = within(code, ram, at + static_cast<std::uint32_t>(2 * k), 2);
			if (!here || k > kMostInList) {
				return std::unexpected(Error{std::format("goods: list 0x{:08X} runs out of the code", at)});
			}
			if (u16(code, *here) == kListEnd) {
				break;
			}
			list.push_back(u16(code, *here));
		}
		out.push_back(std::move(list));
	}
	return out;
}

}  // namespace

Result<GoodsData> parseGoods(rom::Bytes arm9, std::uint32_t arm9Ram, rom::Bytes points, std::uint32_t pointsRam) {
	GoodsData d;
	auto goods = listsAt(arm9, arm9Ram, kGoodsLists, kGoodsListCount + kSealListCount);
	auto bought = listsAt(arm9, arm9Ram, kPointsLists, kPointsListCount);
	if (!goods || !bought) {
		return std::unexpected(goods ? bought.error() : goods.error());
	}
	d.goodsLists.assign(goods->begin(), goods->begin() + kGoodsListCount);
	d.sealLists.assign(goods->begin() + kGoodsListCount, goods->end());
	d.pointsLists = std::move(*bought);
	const auto prices = within(arm9, arm9Ram, kGoodsTable, std::size_t{kGoodsRow} * kGoodsKinds);
	const auto seals = within(arm9, arm9Ram, kSealTable, std::size_t{kSealRow} * kSealRecords);
	const auto pairs = within(points, pointsRam, kPointsTable, 4 * kPointPrices);
	if (!prices || !seals || !pairs) {
		return std::unexpected(Error{"goods: a price table is outside its code"});
	}
	for (std::size_t id = 0; id < kGoodsKinds; ++id) {
		d.goodsPrices.push_back(u32(arm9, *prices + kGoodsRow * id));
	}
	for (std::size_t id = 0; id < kSealRecords; ++id) {
		const std::size_t at = *seals + kSealRow * id;
		d.seals.push_back({arm9[at + kSealNameAt], arm9[at + kSealDescriptionAt], u16(arm9, at + kSealPriceAt)});
	}
	for (std::size_t i = 0; i < kPointPrices; ++i) {
		d.pointPrices.push_back({u16(points, *pairs + 4 * i), u16(points, *pairs + 4 * i + 2)});
	}
	for (const auto &list : d.goodsLists) {
		if (std::ranges::any_of(list, [](std::uint16_t id) { return id >= kGoodsKinds; })) {
			return std::unexpected(Error{"goods: a list names goods past the table"});
		}
	}
	for (const auto &list : d.sealLists) {
		if (std::ranges::any_of(list, [](std::uint16_t id) { return id == 0 || id >= kSealRecords; })) {
			return std::unexpected(Error{"goods: a list names a seal past the table"});
		}
	}
	return d;
}

Result<GoodsData> readGoods(const rom::Image &image) {
	const auto &arm9 = image.header().arm9;
	if (std::size_t{arm9.romOffset} + arm9.size > image.bytes().size()) {
		return std::unexpected(Error{"goods: the ARM9 code lies outside the ROM"});
	}
	const auto overlay = std::ranges::find(image.overlays(), kPointsOverlay, &rom::Overlay::id);
	if (overlay == image.overlays().end()) {
		return std::unexpected(Error{"goods: overlay 7 is missing"});
	}
	auto points = rom::codeAt(image, {kPointsOverlay, 0}, overlay->ramSize);
	if (!points) {
		return std::unexpected(points.error());
	}
	return parseGoods(image.bytes().subspan(arm9.romOffset, arm9.size), arm9.ramAddress, *points, overlay->ramAddress);
}

Result<std::span<const std::uint16_t>> goodsList(const GoodsData &data, GoodsKind kind, std::size_t list) {
	const auto &lists = kind == GoodsKind::Goods ? data.goodsLists : kind == GoodsKind::Seals ? data.sealLists
																							  : data.pointsLists;
	if (list >= lists.size()) {
		return std::unexpected(Error{std::format("goods: kind {} has no list {}", static_cast<int>(kind), list)});
	}
	return std::span<const std::uint16_t>(lists[list]);
}

Result<std::uint32_t> goodsPrice(const GoodsData &data, GoodsKind kind, std::uint16_t number) {
	std::optional<std::uint32_t> price;
	switch (kind) {
	case GoodsKind::Goods:
		if (number < data.goodsPrices.size()) {
			price = data.goodsPrices[number];
		}
		break;
	case GoodsKind::Seals:
		if (number > 0 && number < data.seals.size()) {
			price = data.seals[number].price;
		}
		break;
	case GoodsKind::Points: {
		const auto pair = std::ranges::find(data.pointPrices, number, &PointPrice::item);
		if (pair != data.pointPrices.end()) {
			price = pair->points;
		}
		break;
	}
	}
	if (!price || *price == 0) {
		return std::unexpected(Error{std::format("goods: kind {} does not price {}", static_cast<int>(kind), number)});
	}
	return *price;
}

std::uint32_t sealsHeld(const Holdings &held, std::uint16_t seal) {
	if (seal == 0 || seal > kSealKinds) {
		return 0;
	}
	std::uint32_t n = held.seals[seal - 1u];
	for (std::size_t at = 0; at < held.capsules.size(); at += kPlacementBytes) {
		n += held.capsules[at] == seal ? 1u : 0u;
	}
	return n;
}

Result<std::uint16_t> goodsMost(const GoodsData &data, const Holdings &held, std::uint32_t money, GoodsKind kind,
								std::uint16_t number) {
	auto price = goodsPrice(data, kind, number);
	if (!price) {
		return std::unexpected(price.error());
	}
	const std::uint32_t funds = kind == GoodsKind::Points ? held.points : money;
	std::uint32_t most = std::min<std::uint32_t>(funds / *price, kMostSeals);
	if (kind == GoodsKind::Goods) {
		most = std::min<std::uint32_t>(most, 1);
	}
	return static_cast<std::uint16_t>(most);
}

Result<GoodsRefusal> buyGoods(const GoodsData &data, Holdings &held, std::uint32_t &money, bag::Bag &bag,
							  std::span<const std::uint8_t> pockets, GoodsKind kind, std::uint16_t number,
							  std::uint16_t n) {
	auto price = goodsPrice(data, kind, number);
	if (!price) {
		return std::unexpected(price.error());
	}
	if (n == 0 || (kind == GoodsKind::Goods && n != 1)) {
		return std::unexpected(Error{std::format("goods: {} of {} cannot be bought", n, number)});
	}
	const std::uint32_t total = *price * n;
	const std::uint32_t funds = kind == GoodsKind::Points ? held.points : money;
	if (total > funds) {
		return GoodsRefusal::TooLittle;
	}
	switch (kind) {
	case GoodsKind::Goods: {
		const auto empty = std::ranges::find(held.store, std::uint8_t{0});
		if (empty == held.store.end()) {
			return GoodsRefusal::NoRoom;
		}
		*empty = static_cast<std::uint8_t>(number);
		break;
	}
	case GoodsKind::Seals:
		if (sealsHeld(held, number) + n > kMostSeals) {
			return GoodsRefusal::NoRoom;
		}
		held.seals[number - 1u] = static_cast<std::uint8_t>(held.seals[number - 1u] + n);
		break;
	case GoodsKind::Points:
		if (auto added = bag::add(bag, pockets, number, n); !added) {
			return GoodsRefusal::NoRoom;
		}
		break;
	}
	if (kind == GoodsKind::Points) {
		held.points = static_cast<std::uint16_t>(funds - total);
	} else {
		money = funds - total;
	}
	return GoodsRefusal::None;
}

std::vector<std::uint8_t> saveHoldings(const Holdings &held) {
	std::vector<std::uint8_t> out(held.store.begin(), held.store.end());
	out.insert(out.end(), held.seals.begin(), held.seals.end());
	out.insert(out.end(), held.capsules.begin(), held.capsules.end());
	out.push_back(static_cast<std::uint8_t>(held.points));
	out.push_back(static_cast<std::uint8_t>(held.points >> 8));
	return out;
}

Result<Holdings> loadHoldings(std::span<const std::uint8_t> bytes) {
	Holdings h;
	const std::size_t size = h.store.size() + h.seals.size() + h.capsules.size() + 2;
	if (bytes.size() != size) {
		return std::unexpected(Error{std::format("goods held: {} bytes, not {}", bytes.size(), size)});
	}
	auto at = bytes.begin();
	at = std::ranges::copy_n(at, std::ssize(h.store), h.store.begin()).in;
	at = std::ranges::copy_n(at, std::ssize(h.seals), h.seals.begin()).in;
	std::ranges::copy_n(at, std::ssize(h.capsules), h.capsules.begin());
	h.points = static_cast<std::uint16_t>(bytes[size - 2] | bytes[size - 1] << 8);
	if (h.points > kMostPoints) {
		return std::unexpected(Error{"goods held: points past 9999"});
	}
	return h;
}

}  // namespace pt::sim::mart
