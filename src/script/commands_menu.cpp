// Choice menus and lists: what the engine does for each command (docs/design/script-runner.md).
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

// 64-67: the choice menu (game-scripts.md, Choice menus). 64 and 68 take the options' texts from bank 361, 65 and 69
// from the script's own.
Commands::Meaning setUp(Command command) {
	return [command](Machine &m) -> Result<Flow> {
		std::array<std::uint8_t, 4> b{};
		for (std::uint8_t &x : b) {
			auto got = m.u8();
			if (!got) {
				return std::unexpected(got.error());
			}
			x = *got;
		}
		auto answer = m.u16();
		if (!answer) {
			return std::unexpected(answer.error());
		}
		if (auto set = setVariable(m.state(), *answer, kMenuAsking); !set) {
			return fail(std::format("{}: {}", command, set.error().message));
		}
		constexpr std::uint16_t kChoiceTexts = 361;
		const bool own = command == Command::SetUpOwnMenu || command == Command::SetUpOwnMenuToo;
		const std::uint16_t bank = own ? m.context().messages : kChoiceTexts;
		constexpr std::uint8_t kCancelBit = 1;
		m.state().menu = Menu{b[0], b[1], b[2], (b[3] & kCancelBit) != 0, *answer, bank, {}, false, 0};
		m.state().menu->own = own;
		return Flow::Continue;
	};
}

// 826 and 827 (script-commands/800-899.md, Commands 826 and 827): bit 0 of a byte; the script goes on at the next step.
Commands::Meaning edge(Command command, bool Menu::*side) {
	return [command, side](Machine &m) -> Result<Flow> {
		auto on = m.u8();
		if (!on) {
			return std::unexpected(on.error());
		}
		if (!m.state().menu) {
			return fail(std::format("{} places a choice menu, and no 64 or 65 set one up", command));
		}
		(*m.state().menu).*side = (*on & 1) != 0;
		m.context().until = Until::Frames;
		return Flow::Yield;
	};
}

// 67 shows 64's, 65's or 69's menu, 71 the list 70 made; both wait for the answer.
Commands::Meaning show(Command command, bool list) {
	return [command, list](Machine &m) -> Result<Flow> {
		auto &menu = m.state().menu;
		if (!menu || menu->shown || menu->options.empty() || menu->list != list) {
			return fail(std::format("{}: there is no {} menu with options to show", command, list ? "list" : "choice"));
		}
		if (menu->cursor >= menu->options.size()) {
			return fail(std::format("{}: the cursor starts at {}, past the {} options", command, menu->cursor,
									menu->options.size()));
		}
		menu->shown = true;
		menu->age = 0;
		m.context().answer = menu->variable;
		m.context().until = Until::Menu;
		return Flow::Yield;
	};
}

// 807 (script-commands/700-799.md, The Villa): a width in tiles (a value), then the list 69 and 70 set up is shown and
// waited on as 71's is: 8 rows at most, the rest scrolled. The engine draws 71's width, not this one.
Result<Flow> onShowWideList(Machine &m) {
	auto width = values<1>(m);
	if (!width) {
		return std::unexpected(width.error());
	}
	return show(Command::ShowWideList, true)(m);
}

// 742 (script-commands/700-799.md, Commands 742, 748 and 749): a party slot and a group (values), then a variable;
// shows the tutor's moves of that group as a list at (20, 1), in the table's order, then bank 361's entry 5 (value
// kMenuCancelled), and waits as 71 does: A gives the move, B kMenuCancelled. With a slot it keeps only the moves the
// member can learn and does not know (tutorMovesFor).
Result<Flow> onTutorList(Machine &m) {
	constexpr std::uint16_t kNoSlot = 0xFF, kChoiceTexts = 361, kQuitEntry = 5;
	constexpr std::uint8_t kX = 20, kY = 1;
	auto asked = values<2>(m);
	if (!asked) {
		return std::unexpected(asked.error());
	}
	auto answer = m.u16();
	if (!answer) {
		return std::unexpected(answer.error());
	}
	const auto [slot, group] = *asked;
	const std::span<const TutorMove> table = m.input().tutorMoves;
	if (table.size() != kTutorRows) {
		return fail("742 needs the move tutor's table from overlay 5");
	}
	if (group >= kTutorGroups) {
		return fail(std::format("742 with group {}: the table has {}", group, kTutorGroups));
	}
	if (auto set = setVariable(m.state(), *answer, kMenuAsking); !set) {
		return std::unexpected(set.error());
	}
	std::vector<std::uint16_t> offered;
	if (slot != kNoSlot) {
		auto learnable = tutorMovesFor(m, slot, group, 742);
		if (!learnable) {
			return std::unexpected(learnable.error());
		}
		offered = std::move(*learnable);
	} else {
		for (const TutorMove &row : table) {
			if (row.group == group) {
				offered.push_back(row.move);
			}
		}
	}
	Menu menu{kX, kY, 0, true, *answer, kChoiceTexts, {}, false, 0};
	for (const std::uint16_t move : offered) {
		menu.options.push_back(MenuOption{move, move});
	}
	menu.options.push_back(MenuOption{kQuitEntry, kMenuCancelled});
	menu.list = true;
	menu.moveNames = true;
	m.state().menu = std::move(menu);
	return show(Command::TutorList, true)(m);
}

// 748 (script-commands/700-799.md, Commands 742, 748 and 749): a tile x and y (bytes), a move (a value) and a variable
// (what the game does with it is not known); opens the window of the move's four costs there and holds the script 7
// frames. A move not in the table is refused.
Result<Flow> onOpenTutorCosts(Machine &m) {
	constexpr std::uint16_t kHeldFrames = 7;
	auto x = m.u8();
	auto y = x ? m.u8() : std::unexpected(x.error());
	if (!y) {
		return std::unexpected(y.error());
	}
	auto move = values<1>(m);
	auto unused = move ? m.u16() : std::unexpected(move.error());
	if (!unused) {
		return std::unexpected(unused.error());
	}
	const std::span<const TutorMove> table = m.input().tutorMoves;
	const auto row = std::ranges::find(table, (*move)[0], &TutorMove::move);
	if (row == table.end()) {
		return fail(std::format("748: move {} is not in the move tutor's table", (*move)[0]));
	}
	m.state().tutorCosts = ScriptState::TutorCosts{*x, *y, row->move, row->costs};
	m.context().until = Until::Frames;
	m.context().wait = kHeldFrames - 1;
	return Flow::Yield;
}

// 749 (script-commands/700-799.md, Commands 742, 748 and 749): no operands; closes 748's window.
Result<Flow> onCloseTutorCosts(Machine &m) {
	if (!m.state().tutorCosts) {
		return fail("749: no tutor's window is open");
	}
	m.state().tutorCosts.reset();
	return Flow::Continue;
}

// 774 (script-commands/700-799.md, Command 774): two variables, the first row shown and the cursor's row in the window;
// shows 68's list from there as 71 does, and writes both back after each move. The game takes any values; the engine
// refuses a place outside the list.
Result<Flow> onShowListFrom(Machine &m) {
	auto topIn = m.u16();
	auto rowIn = topIn ? m.u16() : std::unexpected(topIn.error());
	if (!rowIn) {
		return std::unexpected(rowIn.error());
	}
	auto topNow = variable(m.state(), *topIn);
	auto rowNow = topNow ? variable(m.state(), *rowIn) : std::unexpected(topNow.error());
	if (!rowNow) {
		return std::unexpected(rowNow.error());
	}
	auto &menu = m.state().menu;
	if (!menu || menu->shown || menu->options.empty() || !menu->list) {
		return fail("774: there is no list menu with options to show");
	}
	const std::size_t count = menu->options.size();
	const std::size_t rows = std::min<std::size_t>(count, kListRows);
	const std::size_t top = *topNow, row = *rowNow;
	if (top > count - rows || row >= rows) {
		return fail(std::format("774: row {} from {} lies outside a list of {} shown {} at a time", row, top, count,
								rows));
	}
	menu->top = static_cast<std::uint8_t>(top);
	menu->cursor = static_cast<std::uint8_t>(top + row);
	menu->keptIn = std::array<std::uint16_t, 2>{*topIn, *rowIn};
	return show(Command::ShowListFrom, true)(m);
}

// 72 (script-commands/000-099.md, Command 72): a byte, the columns; shows the choice menu as 67 does, its options in
// that many columns. 0 columns draw no menu in the game, and are refused.
Result<Flow> onShowMenuInColumns(Machine &m) {
	auto columns = m.u8();
	if (!columns) {
		return std::unexpected(columns.error());
	}
	if (*columns == 0) {
		return fail("72: a menu of 0 columns draws no options");
	}
	auto &menu = m.state().menu;
	auto shown = show(Command::ShowMenuInColumns, false)(m);
	if (shown && menu) {
		menu->columns = *columns;
	}
	return shown;
}

// 68, 70 and 71 (game-scripts.md, List menus): 68 sets up as 64 does, for a list.
Result<Flow> onSetUpList(Machine &m) {
	auto set = setUp(Command::SetUpList)(m);
	if (set) {
		m.state().menu->list = true;
	}
	return set;
}

Result<Flow> addOption(Machine &m, Command command, MenuOption option) {
	auto &menu = m.state().menu;
	if (!menu || menu->shown) {
		return fail(std::format("{}: there is no choice menu being set up", command));
	}
	if (menu->options.size() >= kMenuMostOptions) {
		return fail(std::format("{}: a choice menu holds at most {} options", command, kMenuMostOptions));
	}
	menu->options.push_back(option);
	return Flow::Continue;
}

// 66's entry and value are bytes.
Result<Flow> onAddOption(Machine &m) {
	auto entry = m.u8();
	auto option = entry.and_then([&](std::uint8_t) { return m.u8(); });
	if (!option) {
		return std::unexpected(option.error());
	}
	return addOption(m, Command::AddOption, MenuOption{*entry, *option});
}

// 669 (game-scripts.md, Choice menus): 66 with the entry and value as values, kept whole.
Result<Flow> onAddValuesOption(Machine &m) {
	auto read = values<2>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	return addOption(m, Command::AddValuesOption, MenuOption{(*read)[0], (*read)[1]});
}

// 70's entry, help and value are values, of which the low bytes count. It makes any menu being set up a list.
Result<Flow> onAddListOption(Machine &m) {
	auto read = values<3>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::array<std::uint16_t, 3> v = *read;
	auto &menu = m.state().menu;
	if (!menu || menu->shown) {
		return fail("70: there is no menu being set up");
	}
	menu->list = true;  // a menu 64, 65 or 69 set up becomes a list too
	if (menu->options.size() >= kMenuMostOptions) {
		return fail(std::format("70: a list menu holds at most {} options", kMenuMostOptions));
	}
	const auto low = [](std::uint16_t x) { return static_cast<std::uint8_t>(x); };
	menu->options.push_back(MenuOption{low(v[0]), low(v[2]), low(v[1])});
	return Flow::Continue;
}

Result<Flow> onYesNo(Machine &m) {
	auto answer = m.u16();
	if (!answer) {
		return std::unexpected(answer.error());
	}
	if (auto known = variable(m.state(), *answer); !known) {
		return fail(std::format("62: {}", known.error().message));
	}
	m.state().choice = 0;
	m.context().answer = *answer;
	m.context().until = Until::Choice;
	return Flow::Yield;
}

}  // namespace

void addMenuCommands(Commands &c) {
	c.set(Command::ShowListFrom, onShowListFrom);
	c.set(Command::TutorList, onTutorList);
	c.set(Command::OpenTutorCosts, onOpenTutorCosts);
	c.set(Command::CloseTutorCosts, onCloseTutorCosts);
	c.set(Command::SetUpMenu, setUp(Command::SetUpMenu));
	c.set(Command::SetUpList, onSetUpList);
	c.set(Command::SetUpOwnMenu, setUp(Command::SetUpOwnMenu));
	c.set(Command::SetUpOwnMenuToo, setUp(Command::SetUpOwnMenuToo));
	c.set(Command::MenuFromRight, edge(Command::MenuFromRight, &Menu::fromRight));
	c.set(Command::MenuFromBottom, edge(Command::MenuFromBottom, &Menu::fromBottom));
	c.set(Command::AddOption, onAddOption);
	c.set(Command::AddValuesOption, onAddValuesOption);
	c.set(Command::AddListOption, onAddListOption);
	c.set(Command::ShowMenu, show(Command::ShowMenu, false));
	c.set(Command::ShowList, show(Command::ShowList, true));
	c.set(Command::ShowWideList, onShowWideList);
	c.set(Command::ShowMenuInColumns, onShowMenuInColumns);
	c.set(Command::YesNo, onYesNo);
}

}  // namespace pt::script
