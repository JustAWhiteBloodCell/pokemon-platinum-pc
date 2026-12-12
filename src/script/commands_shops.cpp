// Shops, and the screens that hold the script: what the engine does for each command (docs/design/script-runner.md).

#include <algorithm>
#include <array>
#include <bit>
#include <format>
#include <string_view>
#include <utility>

#include "script/command_parts.h"
#include "script/movement.h"
#include "script/score.h"

namespace pt::script {

namespace {

// 328 (script-commands/300-399.md, Command 328): waits until the shop is closed.
Result<Flow> onOpenShop(Machine &m) {
	auto list = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!list) {
		return std::unexpected(list.error());
	}
	if (*list >= kShopLists) {
		return fail(std::format("328: shop list {} is past the game's {}", *list, kShopLists));
	}
	m.state().shop = Shop{false, *list};
	m.context().until = Until::Shop;
	return Flow::Yield;
}

// 329 and 330 (script-commands/300-399.md, Commands 329 and 330): a shop of goods of the kind, its list a value; waits
// until the shop is closed.
Result<Flow> openGoodsShop(Machine &m, std::uint8_t kind) {
	auto list = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!list) {
		return std::unexpected(list.error());
	}
	const std::uint8_t lists = kGoodsLists[kind - kGoodsKind];
	if (*list >= lists) {
		return fail(std::format("shop of kind {}: list {} is past its {}", kind, *list, lists));
	}
	m.state().goodsShop = GoodsShop{kind, static_cast<std::uint8_t>(*list)};
	m.context().until = Until::GoodsShop;
	return Flow::Yield;
}

// 728 (script-commands/700-799.md, Command 728): a byte, the list as written; a shop of kind 3, paid in BP, waits until
// closed. The game does not check the list; one past the 2 lists is refused here.
Result<Flow> onOpenBattlePointsShop(Machine &m) {
	auto list = m.u8();
	if (!list) {
		return std::unexpected(list.error());
	}
	const std::uint8_t lists = kGoodsLists[kBattlePointsKind - kGoodsKind];
	if (*list >= lists) {
		return fail(std::format("728 with list {}: past its {}", *list, lists));
	}
	m.state().goodsShop = GoodsShop{kBattlePointsKind, *list};
	m.context().until = Until::GoodsShop;
	return Flow::Yield;
}

// The screen commands with no operands (game-scripts.md, Screens): each opens its screen and waits until it is left.
Commands::Meaning openScreen(Screen screen) {
	return [screen](Machine &m) -> Result<Flow> {
		m.state().screenFrames = 0;
		m.state().screen = screen;
		m.context().until = Until::Screen;
		return Flow::Yield;
	};
}

// 782 (script-commands/700-799.md, Command 782): a variable. Opens the phrase screen and waits until it is left; the
// variable gets 0 now, as quitting leaves it, and whoever runs the screen writes 1 there on CONFIRM.
Result<Flow> onPhraseScreen(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (auto set = setVariable(m.state(), *out, 0); !set) {
		return std::unexpected(set.error());
	}
	m.state().screenFrames = 0;
	m.state().screen = Screen::Phrase;
	m.state().screenVariable = *out;
	m.context().until = Until::Screen;
	return Flow::Yield;
}

// 428 (script-commands/400-499.md, Command 428): no operands. Opens the hatch of the party's first egg whose counter is
// 0 and waits until it is over; the game halts where there is none, and so 428 fails.
Result<Flow> onHatch(Machine &m) {
	const auto &ready = m.input().eggReady;
	if (!ready) {
		return fail("428 asks whether an egg is ready to hatch, and no party is given here");
	}
	if (!*ready) {
		return fail("428 with no egg ready to hatch: the game halts");
	}
	m.state().screenFrames = 0;
	m.state().screen = Screen::Hatch;
	m.context().until = Until::Screen;
	return Flow::Yield;
}

// 437 (script-commands/400-499.md, Command 437): a value picking the records screen, 0-5; waits until the screen is
// closed.
Result<Flow> onShowRecords(Machine &m) {
	auto screen = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!screen) {
		return std::unexpected(screen.error());
	}
	if (*screen >= kRecordScreens) {
		return fail(std::format("437 with {}: only 0-{} are known", *screen, kRecordScreens - 1));
	}
	m.state().recordsScreen = static_cast<std::uint8_t>(*screen);
	m.context().until = Until::Records;
	return Flow::Yield;
}

// 712 (script-commands/700-799.md, Command 712): three values, the first two cut to a byte as the game does; waits
// until the screen is closed.
Result<Flow> onShowFrontierRecord(Machine &m) {
	constexpr std::uint16_t kByte = 0xFF;
	auto v = values<3>(m);
	if (!v) {
		return std::unexpected(v.error());
	}
	m.state().frontierRecord = FrontierRecord{static_cast<std::uint8_t>((*v)[0] & kByte),
											  static_cast<std::uint8_t>((*v)[1] & kByte), (*v)[2]};
	m.context().until = Until::FrontierRecord;
	return Flow::Yield;
}

// 473 (script-commands/400-499.md, Command 473): two values; waits until the screen is closed.
Result<Flow> onShowTowerRecord(Machine &m) {
	auto v = values<2>(m);
	if (!v) {
		return std::unexpected(v.error());
	}
	m.state().towerRecord = TowerRecord{(*v)[0], (*v)[1]};
	m.context().until = Until::TowerRecord;
	return Flow::Yield;
}

// 327: its operand is read and not used.
Result<Flow> onOpenBadgeShop(Machine &m) {
	if (auto unused = m.u16(); !unused) {
		return std::unexpected(unused.error());
	}
	m.state().shop = Shop{true, 0};
	m.context().until = Until::Shop;
	return Flow::Yield;
}

}  // namespace

void addShopCommands(Commands &c) {
	c.set(Command::OpenShop, onOpenShop);
	c.set(Command::OpenBadgeShop, onOpenBadgeShop);
	c.set(Command::OpenGoodsShop, [](Machine &m) { return openGoodsShop(m, kGoodsKind); });
	c.set(Command::OpenShop330, [](Machine &m) { return openGoodsShop(m, kShop330Kind); });
	c.set(Command::OpenBattlePointsShop, onOpenBattlePointsShop);
	c.set(Command::ShowRecords, onShowRecords);
	c.set(Command::BallCapsules, openScreen(Screen::BallCapsules));
	c.set(Command::TownMapView, openScreen(Screen::TownMapView));
	c.set(Command::Overlay121, openScreen(Screen::Overlay121));
	c.set(Command::CardPick, openScreen(Screen::CardPick));
	c.set(Command::PhraseScreen, onPhraseScreen);
	c.set(Command::ContestRecord, openScreen(Screen::ContestRecord));
	c.set(Command::Unnamed634, openScreen(Screen::Unnamed634));
	c.set(Command::Geonet, openScreen(Screen::Geonet));
	c.set(Command::PhraseInterview, openScreen(Screen::PhraseInterview));
	c.set(Command::Hatch, onHatch);
	c.set(Command::Autograph, openScreen(Screen::Autograph));
	c.set(Command::Legend, openScreen(Screen::Legend));
	c.set(Command::ShowFrontierRecord, onShowFrontierRecord);
	c.set(Command::ShowTowerRecord, onShowTowerRecord);
}

}  // namespace pt::script
