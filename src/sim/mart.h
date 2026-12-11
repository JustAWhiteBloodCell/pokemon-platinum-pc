#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "rom/rom.h"
#include "sim/bag.h"

// Buying and selling at a mart (docs/design/shop-screen.md, The deal): what money and the bag become.
namespace pt::sim::mart {

using rom::Result;

inline constexpr std::uint32_t moneyLimit = 999'999;
inline constexpr std::uint16_t pokeBall = 4, premierBall = 12, premierFrom = 10;

// `prices` gives each item's price, `pockets` its bag pocket. An item neither names is refused.

// Buys `n` of `item` at its price each: refused when the money is short, the price is 0 or the bag has no room. Ten
// Poké Balls or more bring one Premier Ball too, when it fits. Returns whether it came. On an error nothing changes.
[[nodiscard]] Result<bool> buy(bag::Bag &bag, std::uint32_t &money, std::span<const std::uint16_t> prices,
							   std::span<const std::uint8_t> pockets, std::uint16_t item, std::uint16_t n);

// Sells `n` of `item` at half its price each, rounded down: refused for a price of 0 or fewer held. Money stops at
// moneyLimit. Returns the money received. On an error nothing changes.
[[nodiscard]] Result<std::uint32_t> sell(bag::Bag &bag, std::uint32_t &money, std::span<const std::uint16_t> prices,
										 std::span<const std::uint8_t> pockets, std::uint16_t item, std::uint16_t n);

// The shops of goods that 329, 330 and 728 open (shop-screen.md, Shops of goods): Underground goods and seals paid in
// money, and bag items paid in Battle Points. Each kind's lists are u16 numbers ended by kListEnd.
enum class GoodsKind : std::uint8_t { Goods = 1, Seals = 2, Points = 3 };
inline constexpr std::uint32_t kGoodsLists = 0x02100AF8;   // 329's 2 lists, then 330's 7 (ARM9)
inline constexpr std::uint32_t kPointsLists = 0x02100AF0;  // 728's 2 (ARM9)
inline constexpr std::size_t kGoodsListCount = 2, kSealListCount = 7, kPointsListCount = 2, kMostInList = 64;
inline constexpr std::uint16_t kListEnd = 0xFFFF;
// The goods table (ARM9): a row of kGoodsRow bytes a goods id, its price the u32 at + 0. Ids below kGoodsKinds,
// where the descriptions start in the names' bank (`likely`, the explainer's reading).
inline constexpr std::uint32_t kGoodsTable = 0x020EC5A8, kGoodsRow = 0x1C;
inline constexpr std::uint16_t kGoodsKinds = 0x8A;
// The seal records (ARM9): kSealRow bytes a seal id, + 2 its name's entry (bank kSealNames), + 6 its u16 price, + 8 its
// description's entry (bank kSealDescriptions). kSealRecords of them, 0 none.
inline constexpr std::uint32_t kSealTable = 0x020F64D0, kSealRow = 10;
inline constexpr std::uint16_t kSealRecords = 81, kSealNames = 12, kSealDescriptions = 542;
inline constexpr std::size_t kSealNameAt = 2, kSealPriceAt = 6, kSealDescriptionAt = 8;
// Overlay 7's table of what 728's items cost in points: kPointPrices pairs of u16 item and u16 points.
inline constexpr std::uint32_t kPointsOverlay = 7, kPointsTable = 0x0224F3F8;
inline constexpr std::size_t kPointPrices = 41;
// What the save holds (saves.md): section 12's store of goods ids (0 none), section 21's seal counts by id - 1 and its
// capsules, each kCapsulePlacements placements of kPlacementBytes whose first byte is a seal id, and section 23's
// points.
inline constexpr std::size_t kStoreBytes = 200, kSealKinds = kSealRecords - 1, kCapsules = 12, kCapsulePlacements = 8,
							 kPlacementBytes = 3, kCapsuleBytes = kCapsulePlacements * kPlacementBytes;
inline constexpr std::uint16_t kMostSeals = 99, kMostPoints = 9999;

struct Seal {
	std::uint8_t name = 0, description = 0;
	std::uint16_t price = 0;
	bool operator==(const Seal &) const = default;
};
struct PointPrice {
	std::uint16_t item = 0, points = 0;
	bool operator==(const PointPrice &) const = default;
};
// What the ROM says of the shops of goods.
struct GoodsData {
	std::vector<std::vector<std::uint16_t>> goodsLists, sealLists, pointsLists;
	std::vector<std::uint32_t> goodsPrices;  // by goods id
	std::vector<Seal> seals;                 // by seal id
	std::vector<PointPrice> pointPrices;
	bool operator==(const GoodsData &) const = default;
};
// Reads them from the ARM9 code, which loads at `arm9Ram`, and overlay 7's, at `pointsRam`. Refuses a table or list
// outside its code, a list with no end within kMostInList numbers, and a goods or seal id past its table.
[[nodiscard]] Result<GoodsData> parseGoods(rom::Bytes arm9, std::uint32_t arm9Ram, rom::Bytes points,
										   std::uint32_t pointsRam);
// Reads them from the player's ROM: the ARM9 code and overlay 7.
[[nodiscard]] Result<GoodsData> readGoods(const rom::Image &image);
// A list by kind and number; refused past the kind's lists.
[[nodiscard]] Result<std::span<const std::uint16_t>> goodsList(const GoodsData &data, GoodsKind kind, std::size_t list);

// What the player holds of them.
struct Holdings {
	std::array<std::uint8_t, kStoreBytes> store{};
	std::array<std::uint8_t, kSealKinds> seals{};
	std::array<std::uint8_t, kCapsules * kCapsuleBytes> capsules{};  // read only
	std::uint16_t points = 0;
	bool operator==(const Holdings &) const = default;
};
// A number's price in its kind's currency: money, or points for Points; refused for one the ROM does not price.
[[nodiscard]] Result<std::uint32_t> goodsPrice(const GoodsData &data, GoodsKind kind, std::uint16_t number);
// How many of a seal the player has, in the case and placed on capsules, against kMostSeals.
[[nodiscard]] std::uint32_t sealsHeld(const Holdings &held, std::uint16_t seal);
// The most of `number` the player can buy now: what the money or points pay for, at most kMostSeals for seals and
// within the room, at most 99 for items, 1 for goods (bought one at a time).
[[nodiscard]] Result<std::uint16_t> goodsMost(const GoodsData &data, const Holdings &held, std::uint32_t money,
											  GoodsKind kind, std::uint16_t number);

enum class GoodsRefusal : std::uint8_t { None, TooLittle, NoRoom };
// Buys `n` of `number` (goods: one, into the store's first empty byte; seals: added to the case, refused past
// kMostSeals held; items: into the bag, paid in points). Nothing changes on a refusal or an error.
[[nodiscard]] Result<GoodsRefusal> buyGoods(const GoodsData &data, Holdings &held, std::uint32_t &money, bag::Bag &bag,
											std::span<const std::uint8_t> pockets, GoodsKind kind,
											std::uint16_t number, std::uint16_t n);

// The holdings' own bytes for a game's state, and back; load refuses bytes of another length.
[[nodiscard]] std::vector<std::uint8_t> saveHoldings(const Holdings &held);
[[nodiscard]] Result<Holdings> loadHoldings(std::span<const std::uint8_t> bytes);

}  // namespace pt::sim::mart
