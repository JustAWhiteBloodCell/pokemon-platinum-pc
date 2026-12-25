#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "apps/field_menu.h"
#include "apps/play.h"
#include "apps/pocket_screen.h"
#include "input/controls.h"
#include "sim/bag.h"
#include "sim/mart.h"

// The mart that script commands 328 and 327 open (docs/design/shop-screen.md): its menu, the list of what it sells,
// the quantity box, YES/NO, and selling from the bag's screen. Rules only: the purchase and the sale are the caller's,
// through the simulation, as the deal stepShopScreen returns.
namespace pt::apps {

// The mart's lines: bank 543 of msgdata/pl_msg.narc, and the bag's bank 7 for selling (shop-screen.md, Lines).
inline constexpr std::uint16_t kMartBank = 543, kSellBank = 7;
inline constexpr std::uint16_t kMartBye = 1, kMartAgain = 2, kMartPoor = 3, kMartHowMany = 4,
							   kMartTotal = 5, kMartThanks = 6, kMartNoRoom = 7, kMartCancel = 8, kMartPrice = 9,
							   kMartBonus = 10, kMartBuy = 15, kMartSell = 16, kMartLeave = 17, kMartMoney = 18, kMartFunds = 19,
							   kMartInBag = 20, kMartTimes = 21, kMartSum = 22;
// The shops of goods' own lines in bank 543 (shop-screen.md, Shops of goods): goods sent to the PC and the PC full;
// a seal placed in the case and the case full; the Battle Points' YES and NO, goodbye, the points window, how many, the
// price in the list, the total (and for a machine, with its move), too few points, the total in the quantity box.
inline constexpr std::uint16_t kGoodsSent = 11, kGoodsFull = 12, kSealPlaced = 13, kSealsFull = 14;
inline constexpr std::uint16_t kPointsYes = 29, kPointsNo = 30, kPointsBye = 31, kPointsHeld = 32, kPointsHowMany = 33,
							   kPointsPrice = 34, kPointsTotal = 35, kPointsMachineTotal = 36, kPointsPoor = 37,
							   kPointsSum = 38;
// The names of goods (bank 626, the entry by id; descriptions from kGoodsDescriptions on) and of seals.
inline constexpr std::uint16_t kGoodsBank = 626, kGoodsDescriptions = sim::mart::kGoodsKinds;
inline constexpr std::uint16_t kSellRefused = 74, kSellHowMany = 75, kSellOffer = 76, kSellDone = 77, kSellMoney = 78,
							   kSellFunds = 79, kSellTimes = 80, kSellSum = 81;
// The menu's window, in tiles, at tile (1, 1).
inline constexpr std::uint32_t kShopMenuColumns = 13;
// The sounds (shop-screen.md, Sounds): a cursor move or a quantity change, a choice or going back, the register.
inline constexpr std::uint16_t kShopMoveSound = 0x638, kShopChoiceSound = 0x5DC, kShopRegisterSound = 0x644;
inline constexpr std::uint8_t kShopRowsShown = 7, kShopMargin = 2;
inline constexpr std::uint16_t kShopMost = 99;
inline constexpr std::uint16_t kPokeBall = 4, kPremierBall = 12, kPremierFrom = 10;

enum class ShopStage : std::uint8_t {
	Menu,         // BUY, SELL, SEE YA!
	List,         // what the mart sells, then CANCEL
	Count,        // the quantity box over the list
	Confirm,      // YES/NO for the total
	Selling,      // the bag's screen
	SellCount,    // the quantity box over the bag
	SellConfirm,  // YES/NO for the offer
	Told,         // a line that waits for A or B, then `next` or `after`
	Closed,
};

// A line in the box: its bank and entry, the page shown.
struct ShopLine {
	std::uint16_t bank = kMartBank, entry = 0;
	std::uint8_t page = 0;
	bool operator==(const ShopLine &) const = default;
};

// What the player agreed to: the caller makes it happen (sim::mart) and says how it went with shopDealt.
struct ShopDeal {
	enum class Kind : std::uint8_t { Buy, Sell };
	Kind kind = Kind::Buy;
	std::uint16_t item = 0, count = 0;
	std::uint32_t money = 0;  // paid for a purchase, received for a sale
	bool operator==(const ShopDeal &) const = default;
};

// What the screen reads of the game each step.
struct ShopFacts {
	std::uint32_t money = 0;  // or a shop of Battle Points' points
	const sim::bag::Bag *bag = nullptr;
	std::span<const std::uint16_t> prices;  // by item
	std::span<const std::uint8_t> pockets;  // by item: its bag pocket
	std::function<std::uint8_t(const ShopLine &)> pages;  // how many pages a line has; none: 1
};

struct ShopScreen {
	std::vector<std::uint16_t> stock;  // in the list's order
	std::optional<sim::mart::GoodsKind> goods;  // a shop of goods, else the mart
	std::vector<GoodsRow> rows;                 // a shop of goods': by the stock's order
	ShopStage stage = ShopStage::Menu, after = ShopStage::Menu;
	std::uint8_t menu = 0;             // the menu's cursor
	PocketPlace place{0, 0};           // the list's: row 0 is its first shown
	std::uint16_t item = 0, count = 1, most = 1;
	std::uint32_t unit = 0;            // the price of one, or what one sells for
	std::uint8_t yesNo = 0;            // 0 YES, 1 NO
	std::optional<ShopLine> line;      // the box's line, none for no box
	std::optional<ShopLine> next;      // Told: the line after this one, before `after`
	std::optional<ShopDeal> dealt;     // the last deal, for the lines that name it
	bool bonus = false;                // a Premier Ball came with the last purchase
	PocketMemory pocketMemory;
	std::optional<PocketScreen> pockets;  // while selling
	std::vector<std::uint16_t> sounds;    // asked for by the last step
	bool closed = false;
};

[[nodiscard]] ShopScreen openShopScreen(std::vector<std::uint16_t> stock);
// A shop of goods (shop-screen.md, Shops of goods): `rows` as many as `stock`.
[[nodiscard]] ShopScreen openGoodsScreen(sim::mart::GoodsKind kind, std::vector<std::uint16_t> stock,
										 std::vector<GoodsRow> rows);

// The list's length: the stock, then CANCEL.
[[nodiscard]] constexpr std::size_t shopListLength(const ShopScreen &screen) { return screen.stock.size() + 1; }

// One frame (shop-screen.md, The flow). Returns the deal YES agreed to; the caller makes it and calls shopDealt.
[[nodiscard]] std::optional<ShopDeal> stepShopScreen(ShopScreen &screen, const ShopFacts &facts,
													 const input::Actions &pressed);
// The deal was made (with a Premier Ball as `bonus`), or refused for want of room: the lines that follow it.
void shopDealt(ShopScreen &screen, const ShopDeal &deal, bool made, bool bonus);

// The screen's art (shop-screen.md, The picture): graphic/shop_gra.narc member 0's tiles in member 1's colours under
// member 2's screen (member 3's for goods and seals); its sprites, the cursor (cells 8, tiles 7) and the arrows (cells
// 5, tiles 4), in member 10's colours; the menus' windows and the message box; the words of banks 543, 7 and 361; and
// the bag's art, for the items' names, descriptions and icons and for selling.
struct ShopArt {
	formats::g2d::Tiles tiles;
	std::vector<std::uint16_t> colors;
	formats::g2d::Screen screen;
	PocketArt::Sprite cursor, arrows;
	formats::g2d::Palettes spriteColors;
	MenuArt menu;
	MessageArt box;
	std::vector<formats::Message> mart, sell, yesNo;
	PocketArt pockets;
	// The shops of goods': shop_gra member 3's screen for goods and seals, and the words of banks 626, 12 and 542.
	formats::g2d::Screen goodsScreen;
	std::vector<formats::Message> goodsNames, sealNames, sealDescriptions;
};
[[nodiscard]] rom::Result<ShopArt> readShopArt(const fs::Tree &tree);
// Each item's price, by item: field 0 of its record (items.md), through the ARM9's item table.
[[nodiscard]] rom::Result<std::vector<std::uint16_t>> readItemPrices(const fs::Tree &tree);

// What the picture shows of the game: the money, and how many of the screen's item the bag holds.
struct ShopShown {
	std::uint32_t money = 0;
	std::uint16_t inBag = 0;
	const sim::bag::Bag *bag = nullptr;
	std::span<const std::uint16_t> prices;  // by item
	std::span<const std::uint8_t> pocketOf; // by item
};
// The screen's picture, 256 x 192, clear where the field shows through (shop-screen.md, The picture). `icon` is the
// list's item's, or the bag's for selling.
[[nodiscard]] render::Picture shopPicture(const ShopArt &art, const ShopScreen &screen, const ShopShown &shown,
										  const ItemIcon *icon = nullptr);
// The item whose icon the picture shows: the list's cursor's, the bag's when selling; none on CANCEL or CLOSE BAG.
[[nodiscard]] std::optional<std::uint16_t> shopShownItem(const ShopScreen &screen, const sim::bag::Bag &bag);

// The mart in play (shop-screen.md, In play): it opens when a script opens one, has the frame while open, makes the
// deals through the game, and closes the game's mart when the screen closes. Its picture goes over the field.
class ShopPlay {
public:
	[[nodiscard]] static rom::Result<ShopPlay> create(const fs::Tree &tree);
	// One frame of the player's presses: whether the mart has it, the field then waiting. On an error the game's mart
	// is closed, so its script goes on.
	[[nodiscard]] rom::Result<bool> step(Game &game, const input::Actions &pressed);
	[[nodiscard]] bool open() const { return screen_.has_value(); }
	// The bag's places, kept between marts.
	[[nodiscard]] const PocketMemory &pocketMemory() const { return pocketMemory_; }
	void setPocketMemory(const PocketMemory &memory) { pocketMemory_ = memory; }
	// The picture over the field while open. Its texture is the renderer's, kept until the picture after the one that
	// draws it has ended; forget() lets go of it before the renderer goes.
	[[nodiscard]] rom::Result<std::span<const PlayDrawing::Overlay>> overlays(render::Renderer &renderer, const Game &game);
	// The sounds the last step asked for (shop-screen.md, Sounds).
	[[nodiscard]] const std::vector<std::uint16_t> &sounds() const { return sounds_; }
	void pictureEnded();
	void forget();

private:
	ShopPlay(const fs::Tree &tree, ShopArt art) : tree_(&tree), art_(std::move(art)) {}
	ShopFacts facts(const Game &game) const;

	const fs::Tree *tree_;
	ShopArt art_;
	std::optional<ShopScreen> screen_;
	PocketMemory pocketMemory_;  // kept between marts while play runs
	std::vector<std::uint16_t> sounds_;
	bool drawn_ = false;  // the texture shows the screen as it stands
	std::map<std::optional<std::uint16_t>, std::optional<ItemIcon>> icons_;  // by item; none where none is read
	std::shared_ptr<const render::Texture> texture_;
	std::vector<std::shared_ptr<const render::Texture>> leaving_, gone_;
	std::vector<PlayDrawing::Overlay> overlays_;
};

}  // namespace pt::apps
