// Messages, buffers, signboards and choice menus: what the engine does for each command (docs/design/script-runner.md).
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

// 58, 59: wait for the player to read on or leave the sign; the runner writes the answer.
Commands::Meaning waitSign(Command command, Until until) {
	return [command, until](Machine &m) -> Result<Flow> {
		std::optional<std::uint8_t> index;
		if (until == Until::Page) {
			auto i = m.u8();
			if (!i) {
				return std::unexpected(i.error());
			}
			index = *i;
		}
		auto answer = m.u16();
		if (!answer) {
			return std::unexpected(answer.error());
		}
		if (auto known = variable(m.state(), *answer); !known) {
			return fail(std::format("{}: {}", command, known.error().message));
		}
		if (index) {
			if (!m.state().board) {
				return fail("58: there is no signboard");
			}
			m.state().message = Message{m.context().messages, *index};
		}
		m.context().answer = *answer;
		m.context().until = until;
		return Flow::Yield;
	};
}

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

// 742 (script-commands/700-799.md, Commands 742, 748 and 749): a party slot and a group (values), then a variable;
// shows the tutor's moves of that group as a list at (20, 1), in the table's order, then bank 361's entry 5 (value
// kMenuCancelled), and waits as 71 does: A gives the move, B kMenuCancelled. With a slot the game keeps only the
// moves the member can learn and does not know, which the engine does not know, and refuses.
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
	if (slot != kNoSlot) {
		return fail(std::format("742 for party slot {}: which moves a member can learn is not known", slot));
	}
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
	Menu menu{kX, kY, 0, true, *answer, kChoiceTexts, {}, false, 0};
	for (const TutorMove &row : table) {
		if (row.group == group) {
			menu.options.push_back(MenuOption{row.move, row.move});
		}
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

// 524 (script-commands/500-599.md, Command 524): no operands; shows the message of the script's bank that the talked-to
// person's event word 6 names, as 44 does.
Result<Flow> onShowTalkerMessage(Machine &m) {
	if (!m.input().talkerKind) {
		return fail("524 asks for the talked-to person, and no one was talked to here");
	}
	m.state().message = Message{m.context().messages, *m.input().talkerKind};
	m.state().windowOpen = true;
	m.context().until = Until::MessageOut;
	return Flow::Yield;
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

// The box says when the message is out (each page takes a press).
Result<Flow> onShowMessage(Machine &m) {
	auto index = m.u8();
	if (!index) {
		return std::unexpected(index.error());
	}
	m.state().message = Message{m.context().messages, *index};
	m.state().windowOpen = true;
	m.context().until = Until::MessageOut;
	return Flow::Yield;
}

// 43 (script-commands/000-099.md, Command 43): 44's message printed whole at once; the script goes on at once. The game
// is held while the glyphs load from the card, a load time the engine does not keep.
Result<Flow> onShowMessageAtOnce(Machine &m) {
	auto index = m.u8();
	if (!index) {
		return std::unexpected(index.error());
	}
	m.state().message = Message{.bank = m.context().messages, .index = *index, .atOnce = true};
	m.state().windowOpen = true;
	return Flow::Continue;
}

// 285 (script-commands/200-299.md, Command 285): two bytes, x and y, then a variable and a value, as written; opens the
// lift's floor box there for whoever draws the field, and sets the variable to kFloorBoxOpen (the box closes when it
// reads 0xFFFF). The game is held while its glyphs load; the engine goes on at once.
Result<Flow> onFloorBox(Machine &m) {
	constexpr std::uint16_t kFloorBoxOpen = 0xEEEE;
	auto x = m.u8();
	auto y = x ? m.u8() : std::unexpected(x.error());
	auto variableId = y ? m.u16() : std::unexpected(y.error());
	auto shown = variableId ? m.u16() : std::unexpected(variableId.error());
	if (!shown) {
		return std::unexpected(shown.error());
	}
	if (auto set = setVariable(m.state(), *variableId, kFloorBoxOpen); !set) {
		return std::unexpected(set.error());
	}
	m.state().floorBox = FloorBox{*x, *y, *variableId, *shown};
	return Flow::Continue;
}

// 45 (script-commands/000-099.md, Command 45): 44 with the message's number in a value, of which the low byte counts.
Result<Flow> onShowMessageBy(Machine &m) {
	auto index = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!index) {
		return std::unexpected(index.error());
	}
	m.state().message = Message{m.context().messages, static_cast<std::uint8_t>(*index)};
	m.state().windowOpen = true;
	m.context().until = Until::MessageOut;
	return Flow::Yield;
}

// 621 (script-commands/600-699.md, Command 621): 44 with the message's number a u16 as written, printed in other glyphs.
Result<Flow> onShowOtherGlyphs(Machine &m) {
	auto index = m.u16();
	if (!index) {
		return std::unexpected(index.error());
	}
	m.state().message = Message{m.context().messages, *index, true};
	m.state().windowOpen = true;
	m.context().until = Until::MessageOut;
	return Flow::Yield;
}

Result<Flow> onWaitPress(Machine &m) {
	m.context().until = Until::Press;
	return Flow::Yield;
}

// 48 waits as 49 does (game-scripts.md, Command 48).
Result<Flow> onWaitKey(Machine &m) {
	m.context().until = Until::Press;
	return Flow::Yield;
}

// 50 waits as 48 does, but a direction ends it too (game-scripts.md, Command 50).
Result<Flow> onWaitKeyOrWay(Machine &m) {
	m.context().until = Until::PressOrWay;
	return Flow::Yield;
}

// 757 (script-commands/700-799.md, Command 757): a buffer (a byte), a 4-byte number, a style and a count of digits.
// Style 0 takes the number's own count and pads nothing, 1 pads with spaces, 2 with zeros, 3 pads nothing. A number
// with more digits than the count gives a text not known, and so do styles past 3.
// Buffer `n` gets `number` in `style` with `count` digits, as 757 and 640 give it; `command` names the asker.
Result<Flow> bufferPadded(Machine &m, std::uint16_t command, std::uint8_t n, std::uint32_t number, std::uint8_t style,
						  std::uint8_t count) {
	if (n >= bufferCount) {
		return fail(std::format("{}: message buffer {} is past the {} kept", command, n, bufferCount));
	}
	constexpr std::array<NumberPad, 4> kPads{NumberPad::None, NumberPad::Spaces, NumberPad::Zeros, NumberPad::None};
	if (style >= kPads.size()) {
		return fail(std::format("{} with style {}: what the game writes is not known", command, style));
	}
	std::uint8_t own = 1;
	for (std::uint32_t rest = number / 10; rest != 0; rest /= 10) {
		++own;
	}
	const std::uint8_t digits = style == 0 ? own : count;
	if (own > digits) {
		return fail(std::format("{}: {} has more than {} digits, and the game's text for it is not known", command,
								number, digits));
	}
	m.state().buffers[n] = Text::PaddedNumber;
	m.state().bufferNumbers[n] = BufferNumber{number, digits, kPads[style]};
	return Flow::Continue;
}

Result<Flow> onBufferPaddedNumber(Machine &m) {
	auto n = m.u8();
	auto value = n ? m.s32() : std::unexpected(n.error());
	auto style = value ? m.u8() : std::unexpected(value.error());
	auto count = style ? m.u8() : std::unexpected(style.error());
	if (!count) {
		return std::unexpected(count.error());
	}
	return bufferPadded(m, 757, *n, static_cast<std::uint32_t>(*value), *style, *count);
}

// 640 (script-commands/600-699.md, Command 640): 757 with a value in place of the 4-byte number.
Result<Flow> onBufferValueNumber(Machine &m) {
	auto n = m.u8();
	if (!n) {
		return std::unexpected(n.error());
	}
	auto value = values<1>(m);
	if (!value) {
		return std::unexpected(value.error());
	}
	auto style = m.u8();
	auto count = style ? m.u8() : std::unexpected(style.error());
	if (!count) {
		return std::unexpected(count.error());
	}
	return bufferPadded(m, 640, *n, (*value)[0], *style, *count);
}

// 207 (script-commands/200-299.md, Command 207): a boy's other character is entry 1, a girl's entry 0.
Result<Flow> onBufferOtherName(Machine &m) {
	auto n = m.u8();
	if (!n) {
		return std::unexpected(n.error());
	}
	if (*n >= bufferCount) {
		return std::unexpected(Error{std::format("message buffer {} is past the {} kept", *n, bufferCount)});
	}
	m.state().buffers[*n] = Text::OtherName;
	m.state().bufferValues[*n] = m.state().gender == 0 ? 1 : 0;
	return Flow::Continue;
}

// 220 (script-commands/200-299.md, Command 220): the rival's starter is the one after the player's, 387, 390, 393 and
// round.
Result<Flow> onBufferRivalStarter(Machine &m) {
	auto n = m.u8();
	if (!n) {
		return std::unexpected(n.error());
	}
	if (*n >= bufferCount) {
		return std::unexpected(Error{std::format("message buffer {} is past the {} kept", *n, bufferCount)});
	}
	auto picked = variable(m.state(), kStarterVariable);
	if (!picked) {
		return std::unexpected(picked.error());
	}
	m.state().buffers[*n] = Text::SpeciesName;
	m.state().bufferValues[*n] = *picked == kStarters[0] ? kStarters[1] : *picked == kStarters[1] ? kStarters[2] : kStarters[0];
	return Flow::Continue;
}

Result<Flow> onCloseMessage(Machine &m) {
	m.state().message.reset();
	m.state().windowOpen = false;
	return Flow::Continue;
}

// The box's last picture stays where it was drawn, so the message is kept for whoever draws it.
Result<Flow> onDropWindow(Machine &m) {
	m.state().windowOpen = false;
	return Flow::Continue;
}

Result<Flow> onBufferMemberName(Machine &m) {
	auto n = m.u8();
	auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!n || !slot) {
		return std::unexpected(!n ? n.error() : slot.error());
	}
	if (*n >= bufferCount) {
		return fail(std::format("message buffer {} is past the {} kept", *n, bufferCount));
	}
	if (!m.input().partySpecies || *slot >= m.input().partySpecies->size()) {
		return fail(std::format("214 names party slot {}, past the party", *slot));
	}
	m.state().buffers[*n] = Text::MemberName;
	m.state().bufferValues[*n] = *slot;
	return Flow::Continue;
}

// 208 (script-commands/200-299.md, Command 208): a party member's species name, the slot a value.
Result<Flow> onBufferMemberSpecies(Machine &m) {
	auto n = m.u8();
	auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!n || !slot) {
		return std::unexpected(!n ? n.error() : slot.error());
	}
	if (*n >= bufferCount) {
		return fail(std::format("message buffer {} is past the {} kept", *n, bufferCount));
	}
	if (!m.input().partySpecies || *slot >= m.input().partySpecies->size()) {
		return fail(std::format("208 names party slot {}, past the party", *slot));
	}
	m.state().buffers[*n] = Text::SpeciesName;
	m.state().bufferValues[*n] = (*m.input().partySpecies)[*slot];
	return Flow::Continue;
}

// 54, 56, 57: signboards. Nothing draws the board yet (O46).
Result<Flow> onShowBoard(Machine &m) {
	auto index = m.u8();
	auto style = index.and_then([&](std::uint8_t) { return m.u8(); });
	auto picture = style.and_then([&](std::uint8_t) { return m.u16(); });
	auto unused = picture.and_then([&](std::uint16_t) { return m.u16(); });
	if (!unused) {
		return std::unexpected(unused.error());
	}
	if (*style > kBoardMostStyle) {
		return fail(std::format("54: signboard style {} is not one the scripts use", *style));
	}
	m.state().board = Board{*style, *picture, boardRequest::kNone, 0};
	m.state().message = Message{m.context().messages, *index};
	m.context().until = Until::MessageOut;
	return Flow::Yield;
}

// 55: a board with no message, posted as request 1 (game-scripts.md, Signboards).
Result<Flow> onBuildBoard(Machine &m) {
	auto style = m.u8();
	auto picture = style.and_then([&](std::uint8_t) { return m.u16(); });
	if (!picture) {
		return std::unexpected(picture.error());
	}
	if (*style > kBuiltBoardMostStyle) {
		return fail(std::format("55: signboard style {} is not one the scripts use", *style));
	}
	m.state().board = Board{*style, *picture, boardRequest::kBuild, 0};
	return Flow::Continue;
}

Result<Flow> onBoardRequest(Machine &m) {
	auto request = m.u8();
	if (!request) {
		return std::unexpected(request.error());
	}
	if (!m.state().board) {
		return fail("56: there is no signboard");
	}
	if (*request == boardRequest::kRemove) {
		m.state().board.reset();
		m.state().message.reset();
	} else if (*request == boardRequest::kClose || *request == boardRequest::kOpen) {
		m.state().board->request = *request;
		m.state().board->frames = 0;
	} else {
		return fail(std::format("56: signboard request {} has no known meaning", *request));
	}
	return Flow::Continue;
}

Result<Flow> onWaitBoard(Machine &m) {
	if (!m.state().board || m.state().board->request == boardRequest::kNone) {
		return Flow::Continue;
	}
	m.context().until = Until::Board;
	m.context().answer = m.state().board->request;  // what is served decides when the script goes on
	return Flow::Yield;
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

Result<Flow> onOpenWindow(Machine &m) {
	m.state().windowOpen = true;
	return Flow::Continue;
}

// A missing line is refused: the game's wait then is not explained (O45).
Result<Flow> onTrainerLine(Machine &m) {
	auto ops = pair(m);
	if (!ops) {
		return std::unexpected(ops.error());
	}
	auto trainer = value(m.state(), ops->first);
	auto kind = value(m.state(), ops->second);
	if (!trainer || !kind) {
		return std::unexpected(!trainer ? trainer.error() : kind.error());
	}
	if (!m.input().trainerText) {
		return fail("230 asks for a trainer's line, and no trainer messages are given here");
	}
	const auto entry = m.input().trainerText(*trainer, *kind);
	if (!entry) {
		return fail(std::format("230: trainer {}, kind {}: the trainer has no line of that kind", *trainer, *kind));
	}
	m.state().message = Message{kTrainerBank, *entry};
	m.state().windowOpen = true;
	m.context().until = Until::MessageOut;
	return Flow::Yield;
}

// 205 and 206: a buffer, a byte, gets the player's or the rival's name.
Commands::Meaning bufferName(Text text) {
	return [text](Machine &m) -> Result<Flow> {
		auto n = m.u8();
		if (!n) {
			return std::unexpected(n.error());
		}
		if (*n >= bufferCount) {
			return std::unexpected(Error{std::format("message buffer {} is past the {} kept", *n, bufferCount)});
		}
		m.state().buffers[*n] = text;
		return Flow::Continue;
	};
}

// 209-211, 213 and 828 (script-commands/200-299.md, Commands 209 and 828, Command 210, Command 211, Command 213): a
// buffer (a byte, never a variable) and an item, a pocket or a number (a value).
Commands::Meaning bufferValue(Text text) {
	return [text](Machine &m) -> Result<Flow> {
		auto n = m.u8();
		if (!n) {
			return std::unexpected(n.error());
		}
		auto item = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		if (!item) {
			return std::unexpected(item.error());
		}
		if (*n >= bufferCount) {
			return std::unexpected(Error{std::format("message buffer {} is past the {} kept", *n, bufferCount)});
		}
		m.state().buffers[*n] = text;
		m.state().bufferValues[*n] = *item;
		return Flow::Continue;
	};
}

// The trendy words learned (save section 34 + 4), or a failure naming `command` where no save gives them.
Result<std::uint32_t> trendyWordsHeld(Machine &m, std::uint16_t command) {
	if (!m.state().trendyWords) {
		return fail(std::format("{} asks for the trendy words learned, and no save gives them", command));
	}
	return *m.state().trendyWords;
}

// 637 (script-commands/600-699.md, Commands 637 and 639): a variable, then a buffer (a value). With every trendy word
// learned the variable gets kNoTrendyWord; else one draw from the field generator, modulo the words not learned,
// picks the one of that rank from bit 0 up, which is learned, its number goes in the variable and its name in the
// buffer.
Result<Flow> onTeachTrendyWord(Machine &m) {
	constexpr std::uint16_t kNoTrendyWord = 0xFFFF;
	constexpr std::uint32_t kAllWords = 0xFFFFFFFF;
	constexpr std::uint8_t kWords = 32;
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto n = values<1>(m);
	if (!n) {
		return std::unexpected(n.error());
	}
	auto learned = trendyWordsHeld(m, 637);
	if (!learned) {
		return std::unexpected(learned.error());
	}
	if ((*n)[0] >= bufferCount) {
		return fail(std::format("637: message buffer {} is past the {} kept", (*n)[0], bufferCount));
	}
	if (*learned == kAllWords) {
		auto set = setVariable(m.state(), *out, kNoTrendyWord);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	}
	auto draw = fieldDraw(m, "637");
	if (!draw) {
		return std::unexpected(draw.error());
	}
	auto rank = static_cast<int>(*draw % static_cast<unsigned>(std::popcount(~*learned)));
	std::uint8_t word = 0;
	for (; word < kWords; ++word) {
		if ((*learned >> word & 1) == 0 && rank-- == 0) {
			break;
		}
	}
	m.state().trendyWords = *learned | 1u << word;
	m.state().buffers[(*n)[0]] = Text::TrendyWord;
	m.state().bufferValues[(*n)[0]] = word;
	auto set = setVariable(m.state(), *out, word);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 639 (script-commands/600-699.md, Commands 637 and 639): a variable, which gets 1 when every trendy word is learned,
// else 0.
Result<Flow> onAllTrendyWords(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto learned = trendyWordsHeld(m, 639);
	if (!learned) {
		return std::unexpected(learned.error());
	}
	auto set = setVariable(m.state(), *out, ~*learned == 0 ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 627 (script-commands/600-699.md, Command 627): 609's operands, a backdrop's name; the script goes on at the next frame.
Result<Flow> onBufferBackdrop(Machine &m) {
	auto filled = bufferValue(Text::BackdropName)(m);
	if (!filled) {
		return filled;
	}
	m.context().until = Until::Frames;
	return Flow::Yield;
}

// 839 (script-commands/800-899.md, Commands 839 and 835): a buffer (a byte) and a floor (a byte, 0-5), whose name the
// buffer names: floor 0 (the basement) is kBasementEntry of the floors' bank, floors 1-5 the entries from
// kFirstFloorEntry.
Result<Flow> onBufferFloor(Machine &m) {
	constexpr std::uint8_t kFloors = 6;
	constexpr std::uint16_t kBasementEntry = 121, kFirstFloorEntry = 116;
	auto n = m.u8();
	auto floor = n.and_then([&](std::uint8_t) { return m.u8(); });
	if (!floor) {
		return std::unexpected(floor.error());
	}
	if (*n >= bufferCount || *floor >= kFloors) {
		return fail(std::format("839: floor {} into buffer {}", *floor, *n));
	}
	m.state().buffers[*n] = Text::FloorName;
	m.state().bufferValues[*n] = *floor == 0 ? kBasementEntry : static_cast<std::uint16_t>(kFirstFloorEntry + *floor - 1);
	return Flow::Continue;
}

// 217, 340-342, 668, 836 and 838 (script-commands/200-299.md, Commands 217 and 340-342): the person who changes the
// player's look. A buffer is a byte, never a variable.
Result<std::uint8_t> bufferNumber(Machine &m) {
	auto n = m.u8();
	if (!n) {
		return std::unexpected(n.error());
	}
	if (*n >= bufferCount) {
		return std::unexpected(Error{std::format("message buffer {} is past the {} kept", *n, bufferCount)});
	}
	return *n;
}

Result<Flow> onBufferLook(Machine &m) {
	auto n = bufferNumber(m);
	if (!n) {
		return std::unexpected(n.error());
	}
	const auto &looks = m.input().looks;
	const auto look = std::ranges::find(looks, m.state().look, &Look::id);
	if (look == looks.end()) {
		return fail(std::format("217: look {} is not one of the gender's looks", m.state().look));
	}
	m.state().buffers[*n] = Text::ClassWithArticle;
	m.state().bufferValues[*n] = look->trainerClass;
	return Flow::Continue;
}

Result<std::array<Look, kLookRows>> offered(Machine &m, Command command) {
	if (!m.input().offeredLooks) {
		return fail(std::format("{} asks for the looks offered, and no code is given here", static_cast<int>(command)));
	}
	return *m.input().offeredLooks;
}

Result<Flow> onBufferLooks(Machine &m) {
	auto looks = offered(m, Command::BufferLooks);
	if (!looks) {
		return std::unexpected(looks.error());
	}
	for (std::size_t row = 0; row < kLookRows; ++row) {
		m.state().buffers[row] = Text::ClassWithArticle;
		m.state().bufferValues[row] = (*looks)[row].trainerClass;
	}
	return Flow::Continue;
}

// 341 and 668: a row (a value) and a variable out, which gets the row's class or its look.
Commands::Meaning lookOfRow(Command command, bool classOut) {
	return [command, classOut](Machine &m) -> Result<Flow> {
		auto row = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
		auto out = m.u16();
		if (!row || !out) {
			return std::unexpected(!row ? row.error() : out.error());
		}
		auto looks = offered(m, command);
		if (!looks) {
			return std::unexpected(looks.error());
		}
		if (*row >= kLookRows) {
			return fail(std::format("{} with row {}: there are {}", static_cast<int>(command), *row, kLookRows));
		}
		const Look &look = (*looks)[*row];
		auto set = setVariable(m.state(), *out, classOut ? look.trainerClass : look.id);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	};
}

Result<Flow> onSetLook(Machine &m) {
	auto look = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!look) {
		return std::unexpected(look.error());
	}
	m.state().look = static_cast<std::uint8_t>(*look);  // the game keeps a byte
	return Flow::Continue;
}

Result<Flow> onClearBuffer(Machine &m) {
	auto n = bufferNumber(m);
	if (!n) {
		return std::unexpected(n.error());
	}
	m.state().buffers[*n] = Text::None;
	m.state().bufferValues[*n] = 0;
	return Flow::Continue;
}

Result<Flow> onGetGender(Machine &m) {
	auto id = m.u16();
	if (!id) {
		return std::unexpected(id.error());
	}
	auto set = setVariable(m.state(), *id, m.state().gender);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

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

void addTextCommands(Commands &c) {
	c.set(Command::HasMoney, onHasMoney);
	c.set(Command::HasMoneyValue, onHasMoneyValue);
	c.set(Command::TakeMoney, onTakeMoney);
	c.set(Command::BufferValueNumber, onBufferValueNumber);
	c.set(Command::PrizeEntry, onPrizeEntry);
	c.set(Command::HasCoins, onHasCoins);
	c.set(Command::TakeCoins, onTakeCoins);
	c.set(Command::ShowListFrom, onShowListFrom);
	c.set(Command::TutorList, onTutorList);
	c.set(Command::OpenTutorCosts, onOpenTutorCosts);
	c.set(Command::CloseTutorCosts, onCloseTutorCosts);
	c.set(Command::TeachTrendyWord, onTeachTrendyWord);
	c.set(Command::AllTrendyWords, onAllTrendyWords);
	for (const CountBox *kind : {&kMoneyBox, &kCoinBox}) {
		c.set(kind->open, [kind](Machine &m) { return openBox(m, *kind); });
		c.set(kind->close, [kind](Machine &m) { return closeBox(m, *kind); });
		c.set(kind->redraw, [kind](Machine &m) { return redrawBox(m, *kind); });
	}
	c.set(Command::ShowMessage, onShowMessage);
	c.set(Command::ShowTalkerMessage, onShowTalkerMessage);
	c.set(Command::ShowMessageAtOnce, onShowMessageAtOnce);
	c.set(Command::FloorBox, onFloorBox);
	c.set(Command::ShowMessageBy, onShowMessageBy);
	c.set(Command::ShowOtherGlyphs, onShowOtherGlyphs);
	c.set(Command::WaitPress, onWaitPress);
	c.set(Command::WaitKey, onWaitKey);
	c.set(Command::WaitKeyOrWay, onWaitKeyOrWay);
	c.set(Command::BufferPlayerName, bufferName(Text::PlayerName));
	c.set(Command::BufferRivalName, bufferName(Text::RivalName));
	c.set(Command::BufferOtherName, onBufferOtherName);
	c.set(Command::BufferRivalStarter, onBufferRivalStarter);
	c.set(Command::BufferItem, bufferValue(Text::ItemName));
	c.set(Command::BufferLook, onBufferLook);
	c.set(Command::BufferLooks, onBufferLooks);
	c.set(Command::LookClass, lookOfRow(Command::LookClass, true));
	c.set(Command::LookId, lookOfRow(Command::LookId, false));
	c.set(Command::SetLook, onSetLook);
	c.set(Command::BufferClass, bufferValue(Text::ClassWithArticle));
	c.set(Command::BufferAccessory, bufferValue(Text::AccessoryName));
	c.set(Command::BufferBackdrop, onBufferBackdrop);
	c.set(Command::ClearBuffer, onClearBuffer);
	c.set(Command::BufferItemWithArticle, bufferValue(Text::ItemWithArticle));
	c.set(Command::BufferMachineMove, bufferValue(Text::MachineMove));
	c.set(Command::BufferPocket, bufferValue(Text::PocketName));
	c.set(Command::BufferNumber, bufferValue(Text::Number));
	c.set(Command::BufferPaddedNumber, onBufferPaddedNumber);
	c.set(Command::GetGender, onGetGender);
	c.set(Command::CloseMessage, onCloseMessage);
	c.set(Command::DropWindow, onDropWindow);
	c.set(Command::BufferMemberName, onBufferMemberName);
	c.set(Command::BufferMemberSpecies, onBufferMemberSpecies);
	c.set(Command::BufferAppName, bufferValue(Text::AppName));
	c.set(Command::BufferFloor, onBufferFloor);
	c.set(Command::BufferAccessoryWithArticle, bufferValue(Text::AccessoryWithArticle));
	c.set(Command::ShowBoard, onShowBoard);
	c.set(Command::BuildBoard, onBuildBoard);
	c.set(Command::BoardRequest, onBoardRequest);
	c.set(Command::WaitBoard, onWaitBoard);
	c.set(Command::BoardPage, waitSign(Command::BoardPage, Until::Page));
	c.set(Command::LeaveSign, waitSign(Command::LeaveSign, Until::Leave));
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
	c.set(Command::ShowMenuInColumns, onShowMenuInColumns);
	c.set(Command::YesNo, onYesNo);
	c.set(Command::OpenWindow, onOpenWindow);
	c.set(Command::TrainerLine, onTrainerLine);
}

}  // namespace pt::script
