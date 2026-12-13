// Money, coins and their boxes: what the engine does for each command (docs/design/script-runner.md).
// What each command does, with its evidence, is in docs/re/game-scripts.md.

#include <algorithm>
#include <array>
#include <bit>
#include <format>
#include <string_view>
#include <utility>

#include "script/command_parts.h"
#include "script/score.h"
#include "script/movement.h"

namespace pt::script {

namespace {

// 113 (script-commands/100-199.md, Command 113): a variable out, then an amount of four bytes, never a variable. The
// variable gets 1 if the player has at least that much money, else 0.
// The money the save gives, less what 419 took this step; `command` names the asker when no save gives it.
Result<std::uint32_t> moneyLeft(Machine &m, std::uint16_t command) {
	if (!m.input().money) {
		return fail(std::format("{} asks for the money, and no save is given", command));
	}
	return *m.input().money - std::min(*m.input().money, m.state().moneyTaken);
}

Result<Flow> onHasMoney(Machine &m) {
	auto out = m.u16();
	auto amount = out.and_then([&](std::uint16_t) { return m.s32(); });
	if (!amount) {
		return std::unexpected(amount.error());
	}
	auto money = moneyLeft(m, 113);
	if (!money) {
		return std::unexpected(money.error());
	}
	auto set = setVariable(m.state(), *out, *money >= static_cast<std::uint32_t>(*amount) ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 427 (script-commands/400-499.md, Command 427): a variable, then an amount (a value); the variable gets 1 if the
// money left is at least the amount, else 0.
Result<Flow> onHasMoneyValue(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto amount = values<1>(m);
	if (!amount) {
		return std::unexpected(amount.error());
	}
	auto money = moneyLeft(m, 427);
	if (!money) {
		return std::unexpected(money.error());
	}
	auto set = setVariable(m.state(), *out, *money >= (*amount)[0] ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 678 (script-commands/600-699.md, Command 678): an entry (a value), then two variables, which get the entry's item
// and price from the prize table. The game checks no bound; the engine fails past the table.
Result<Flow> onPrizeEntry(Machine &m) {
	auto entry = values<1>(m);
	if (!entry) {
		return std::unexpected(entry.error());
	}
	auto item = m.u16();
	auto price = item ? m.u16() : std::unexpected(item.error());
	if (!price) {
		return std::unexpected(price.error());
	}
	const std::span<const std::uint16_t> table = m.input().prizes;
	if (table.size() != kPrizeEntries * kPrizeHalfwords) {
		return fail("678 needs the prize table from the ARM9 code");
	}
	if ((*entry)[0] >= kPrizeEntries) {
		return fail(std::format("678 asks for prize {}, past the {} in the table", (*entry)[0], kPrizeEntries));
	}
	const std::size_t at = std::size_t{(*entry)[0]} * kPrizeHalfwords;
	for (const auto &[variable, value] : {std::pair{*item, table[at]}, std::pair{*price, table[at + 1]}}) {
		if (auto set = setVariable(m.state(), variable, value); !set) {
			return std::unexpected(set.error());
		}
	}
	return Flow::Continue;
}

// The coins, or a failure naming `command` where no save gives them.
Result<std::uint16_t> coinsHeld(Machine &m, std::uint16_t command) {
	if (!m.state().coins) {
		return fail(std::format("{} asks for the coins, and no save gives them", command));
	}
	return *m.state().coins;
}

// 681 (script-commands/600-699.md, Command 681): a variable, then a variable holding an amount; the first gets 1 if the
// coins are at least the amount, else 0.
Result<Flow> onHasCoins(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto amount = values<1>(m);
	if (!amount) {
		return std::unexpected(amount.error());
	}
	auto coins = coinsHeld(m, 681);
	if (!coins) {
		return std::unexpected(coins.error());
	}
	auto set = setVariable(m.state(), *out, *coins >= (*amount)[0] ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 680 (script-commands/600-699.md, Command 680): a variable holding an amount, taken from the coins only if they hold
// that many; else the coins stay.
Result<Flow> onTakeCoins(Machine &m) {
	auto amount = values<1>(m);
	if (!amount) {
		return std::unexpected(amount.error());
	}
	auto coins = coinsHeld(m, 680);
	if (!coins) {
		return std::unexpected(coins.error());
	}
	if (*coins >= (*amount)[0]) {
		m.state().coins = static_cast<std::uint16_t>(*coins - (*amount)[0]);
	}
	return Flow::Continue;
}

// The most coins the player can hold (script-commands/100-199.md, Command 121).
constexpr std::uint32_t kCoinCap = 50000;

// 121 (script-commands/100-199.md, Command 121): an amount (a value) is added to the coins, which stop at kCoinCap;
// coins already at the cap or past it stay as they are.
Result<Flow> onAddCoins(Machine &m) {
	auto amount = values<1>(m);
	if (!amount) {
		return std::unexpected(amount.error());
	}
	auto coins = coinsHeld(m, 121);
	if (!coins) {
		return std::unexpected(coins.error());
	}
	if (*coins < kCoinCap) {
		m.state().coins = static_cast<std::uint16_t>(std::min<std::uint32_t>(std::uint32_t{*coins} + (*amount)[0], kCoinCap));
	}
	return Flow::Continue;
}

// 630 (script-commands/600-699.md, Command 630): a variable, then an amount (a value); the variable gets 1 if the coins
// and the amount together are no more than kCoinCap, else 0.
Result<Flow> onCanAddCoins(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto amount = values<1>(m);
	if (!amount) {
		return std::unexpected(amount.error());
	}
	auto coins = coinsHeld(m, 630);
	if (!coins) {
		return std::unexpected(coins.error());
	}
	auto set = setVariable(m.state(), *out, std::uint32_t{*coins} + (*amount)[0] <= kCoinCap ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 419 (script-commands/400-499.md, Command 419): an amount (a value) is taken from the money, which stops at 0.
Result<Flow> onTakeMoney(Machine &m) {
	auto amount = values<1>(m);
	if (!amount) {
		return std::unexpected(amount.error());
	}
	auto money = moneyLeft(m, 419);
	if (!money) {
		return std::unexpected(money.error());
	}
	m.state().moneyTaken += std::min<std::uint32_t>(*money, (*amount)[0]);
	return Flow::Continue;
}

// 112 (script-commands/100-199.md, Command 112): an amount of four bytes, never read as a variable, taken from the
// money, which stops at 0.
Result<Flow> onTakeMoneyRaw(Machine &m) {
	auto amount = m.s32();
	if (!amount) {
		return std::unexpected(amount.error());
	}
	auto money = moneyLeft(m, 112);
	if (!money) {
		return std::unexpected(money.error());
	}
	m.state().moneyTaken += std::min<std::uint32_t>(*money, static_cast<std::uint32_t>(*amount));
	return Flow::Continue;
}

// The money box's window in tiles, the coins box's, and the screen's, which a box with its frame (a tile all round)
// must fit.
constexpr std::uint16_t kMoneyBoxColumns = 10, kMoneyBoxRows = 4, kCoinBoxRows = 2, kScreenColumns = 32,
						kScreenRows = 24;

// A box that shows a count, opened at a tile, drawn again and closed: the money box (114-116) and the coins box
// (117-119).
struct CountBox {
	std::optional<ScriptState::MoneyBox> ScriptState::*box;
	std::uint16_t rows;
	std::string_view name;  // for errors
	Command open, close, redraw;
};
constexpr CountBox kMoneyBox{&ScriptState::moneyBox, kMoneyBoxRows, "money", Command::OpenMoneyBox,
							 Command::CloseMoneyBox, Command::RedrawMoneyBox};
constexpr CountBox kCoinBox{&ScriptState::coinBox, kCoinBoxRows, "coins", Command::OpenCoinBox, Command::CloseCoinBox,
							Command::RedrawCoinBox};

// 114 and 117 (script-commands/100-199.md, Commands 114, 115 and 116; Commands 117, 118 and 119): two values, the box's
// tile. The game draws it at once, with the count as it is then.
Result<Flow> openBox(Machine &m, const CountBox &kind) {
	auto x = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	auto y = x.and_then([&](std::uint16_t) { return m.u16(); }).and_then([&](std::uint16_t o) {
		return value(m.state(), o);
	});
	if (!y) {
		return std::unexpected(y.error());
	}
	if (*x < 1 || *y < 1 || *x + kMoneyBoxColumns + 1 > kScreenColumns || *y + kind.rows + 1 > kScreenRows) {
		return fail(std::format("{}: a {} box at tile ({}, {}) does not fit the screen",
								std::to_underlying(kind.open), kind.name, *x, *y));
	}
	m.state().*kind.box = ScriptState::MoneyBox{static_cast<std::uint8_t>(*x), static_cast<std::uint8_t>(*y), 0};
	return Flow::Continue;
}

Result<Flow> closeBox(Machine &m, const CountBox &kind) {
	if (!(m.state().*kind.box)) {
		return fail(std::format("{} closes a {} box, and none is open", std::to_underlying(kind.close), kind.name));
	}
	(m.state().*kind.box).reset();
	return Flow::Continue;
}

// 116 and 119: the box shows the count as it is now.
Result<Flow> redrawBox(Machine &m, const CountBox &kind) {
	auto &box = m.state().*kind.box;
	if (!box) {
		return fail(std::format("{} redraws a {} box, and none is open", std::to_underlying(kind.redraw), kind.name));
	}
	++box->redraws;
	return Flow::Continue;
}

}  // namespace

void addMoneyCommands(Commands &c) {
	c.set(Command::HasMoney, onHasMoney);
	c.set(Command::HasMoneyValue, onHasMoneyValue);
	c.set(Command::TakeMoney, onTakeMoney);
	c.set(Command::TakeMoneyRaw, onTakeMoneyRaw);
	c.set(Command::PrizeEntry, onPrizeEntry);
	c.set(Command::HasCoins, onHasCoins);
	c.set(Command::TakeCoins, onTakeCoins);
	c.set(Command::AddCoins, onAddCoins);
	c.set(Command::CanAddCoins, onCanAddCoins);
	for (const CountBox *kind : {&kMoneyBox, &kCoinBox}) {
		c.set(kind->open, [kind](Machine &m) { return openBox(m, *kind); });
		c.set(kind->close, [kind](Machine &m) { return closeBox(m, *kind); });
		c.set(kind->redraw, [kind](Machine &m) { return redrawBox(m, *kind); });
	}
}

}  // namespace pt::script
