// The Frontier's text commands (frontier-scripts.md, Text): the message box, menus, the YES/NO box and the word slots,
// kept in the scene's state for whoever draws it.

#include <format>

#include "frontier/commands.h"

namespace pt::frontier {

namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

namespace id {
inline constexpr std::uint16_t kAtOnce = 15, kAtSpeed = 16, kHurried = 17, kCloseBox = 18, kSharedMenu = 26,
							   kSceneMenu = 27, kRow = 28, kShowMenu = 29, kYesNo = 31, kRightEdge = 202,
							   kNumber = 122, kPlayerName = 123, kPartnerName = 124, kMoveName = 125,
							   kSpeciesName = 126, kBank624 = 127;
}  // namespace id

constexpr std::uint16_t kUnchoosable = 0xFA, kUnchoosableValue = 0xFFFD;  // 28 keeps 0xFA as -3
constexpr std::uint16_t kChoiceSound = 0x5DC;

// 15, 16 and 17 (h M): message M of the scene's bank in the box, which opens if it is shut. 15 prints it at once and
// runs on; 16 and 17 wait until it is all out.
Result<Flow> onMessage(Machine &m) {
	auto entry = m.u16();
	if (!entry) {
		return std::unexpected(entry.error());
	}
	const Printing printing = m.command() == id::kAtOnce   ? Printing::AtOnce
							  : m.command() == id::kAtSpeed ? Printing::AtSpeed
															: Printing::Hurried;
	m.state().boxOpen = true;
	m.state().text = BoxText{*entry, printing};
	if (printing == Printing::AtOnce) {
		return Flow::Continue;
	}
	m.context().until = Until::Printed;
	m.context().waitOn = static_cast<std::uint16_t>(m.state().frame);
	return Flow::Yield;
}

// 18: the box closes; the game asserts when none is open.
Result<Flow> onCloseBox(Machine &m) {
	if (!m.state().boxOpen) {
		return fail("18 closes a box that is not open");
	}
	m.state().boxOpen = false;
	m.state().text.reset();
	return Flow::Continue;
}

// 26 and 27 (b X, b Y, b R, b B, h V): a menu at tile (X, Y), its cursor on row R, B answering when B is 1; V is set
// to 0 and then to kMenuOpen until 29's answer. The script yields to the next frame.
Result<Flow> onMenu(Machine &m) {
	std::array<std::uint8_t, 4> b{};
	for (std::uint8_t &v : b) {
		auto read = m.u8();
		if (!read) {
			return std::unexpected(read.error());
		}
		v = *read;
	}
	auto variable = m.u16();
	if (!variable) {
		return std::unexpected(variable.error());
	}
	std::uint16_t *out = variableAt(m.state(), m.context(), *variable);
	if (out == nullptr) {
		return fail(std::format("{}: {:#x} names no variable", m.command(), *variable));
	}
	if (m.state().menu) {
		return fail(std::format("{}: a menu is already made", m.command()));
	}
	const auto [x, y, cursor, cancels] = b;
	if (cancels > 1) {
		return fail(std::format("{}: B allowed is {}", m.command(), cancels));
	}
	*out = kMenuOpen;
	m.state().menu =
		Menu{.x = x, .y = y, .cursor = cursor, .cancels = cancels == 1, .sharedBank = m.command() == id::kSharedMenu,
			 .variable = *variable, .rows = {}};
	return Flow::Yield;
}

Result<Menu *> madeMenu(Machine &m) {
	if (!m.state().menu || m.state().menu->shown) {
		return fail(std::format("{} needs a menu 26 or 27 made and 29 has not shown", m.command()));
	}
	return &*m.state().menu;
}

// 28 (h L, h H, h V): a row labelled L giving V.
Result<Flow> onRow(Machine &m) {
	std::array<std::uint16_t, 3> o{};
	for (std::uint16_t &v : o) {
		auto read = m.u16();
		if (!read) {
			return std::unexpected(read.error());
		}
		v = *read;
	}
	auto menu = madeMenu(m);
	if (!menu) {
		return std::unexpected(menu.error());
	}
	if ((*menu)->rows.size() >= kMenuRows) {
		return fail(std::format("28: a menu of more than {} rows", kMenuRows));
	}
	const auto [label, help, value] = o;
	(*menu)->rows.push_back(MenuRow{label, help, value == kUnchoosable ? kUnchoosableValue : value});
	return Flow::Continue;
}

// 202 (b E): with 1, the menu's x is its right edge.
Result<Flow> onRightEdge(Machine &m) {
	auto edge = m.u8();
	auto menu = edge ? madeMenu(m) : std::unexpected(edge.error());
	if (!menu) {
		return std::unexpected(menu.error());
	}
	if (*edge > 1) {
		return fail(std::format("202 {}", *edge));
	}
	(*menu)->rightEdge = *edge == 1;
	return Flow::Continue;
}

// 29: the menu shows, and the script waits for its answer.
Result<Flow> onShowMenu(Machine &m) {
	auto menu = madeMenu(m);
	if (!menu) {
		return std::unexpected(menu.error());
	}
	if ((*menu)->rows.empty() || (*menu)->cursor >= (*menu)->rows.size()) {
		return fail(std::format("29: a menu of {} rows with its cursor on {}", (*menu)->rows.size(), (*menu)->cursor));
	}
	(*menu)->shown = true;
	m.context().until = Until::Menu;
	return Flow::Yield;
}

// 31 (h V, b C): the YES/NO box, its cursor on C; the script waits, and V is 0 for YES, 1 for NO or B.
Result<Flow> onYesNo(Machine &m) {
	auto variable = m.u16();
	auto cursor = variable ? m.u8() : std::unexpected(variable.error());
	if (!cursor) {
		return std::unexpected(cursor.error());
	}
	if (variableAt(m.state(), m.context(), *variable) == nullptr || *cursor > 1 || m.state().yesNo) {
		return fail(std::format("31 {:#x} {}", *variable, *cursor));
	}
	m.state().yesNo = YesNo{*variable, *cursor};
	m.context().until = Until::YesNo;
	return Flow::Yield;
}

// 122-127 (b S, ...): word slot S.
Result<Flow> onWord(Machine &m) {
	auto slot = m.u8();
	if (!slot) {
		return std::unexpected(slot.error());
	}
	Word w;
	const std::uint16_t c = m.command();
	if (c != id::kPlayerName && c != id::kPartnerName) {
		auto value = m.value();
		if (!value) {
			return std::unexpected(value.error());
		}
		w.value = *value;
	}
	if (c == id::kSpeciesName) {
		auto form = m.u16();
		auto count = form ? m.u8() : std::unexpected(form.error());
		if (!count) {
			return std::unexpected(count.error());
		}
		w.form = *form;
		w.count = *count;
	}
	w.kind = c == id::kNumber		  ? WordKind::Number
			 : c == id::kPlayerName  ? WordKind::PlayerName
			 : c == id::kPartnerName ? WordKind::PartnerName
			 : c == id::kMoveName	  ? WordKind::MoveName
			 : c == id::kSpeciesName ? WordKind::SpeciesName
									 : WordKind::Bank624Entry;
	if (*slot >= kWordSlots) {
		return fail(std::format("{}: word slot {}", c, *slot));
	}
	m.state().words[*slot] = w;
	return Flow::Continue;
}

}  // namespace

Result<bool> answered(State &state, Context &c, const script::Input *input) {
	const std::uint16_t pressed = input ? input->pressed : 0;
	const auto give = [&](std::uint16_t variable, std::uint16_t value) -> Result<bool> {
		std::uint16_t *out = variableAt(state, c, variable);
		if (out == nullptr) {
			return fail(std::format("the answer's variable {:#x} is not the waiting script's", variable));
		}
		*out = value;
		// The game reads the key in one pass and runs the script on in a later one: two frames after a YES/NO's
		// key, four after a menu's (tools/harness/frontier_text_keys.py).
		constexpr std::uint8_t kYesNoFrames = 2, kMenuFrames = 4;
		c.frames = c.until == Until::Menu ? kMenuFrames : kYesNoFrames;
		c.until = Until::Frames;
		return false;
	};
	if (c.until == Until::Menu) {
		if (!state.menu || !state.menu->shown) {
			return fail("29 waits for a menu that is not there");
		}
		Menu &menu = *state.menu;
		const auto rows = static_cast<std::uint8_t>(menu.rows.size());
		if ((pressed & script::pad::up) != 0 && menu.cursor > 0) {
			--menu.cursor;
		} else if ((pressed & script::pad::down) != 0 && menu.cursor + 1 < rows) {
			++menu.cursor;
		}
		std::optional<std::uint16_t> answer;
		if ((pressed & script::pad::a) != 0) {
			answer = menu.rows[menu.cursor].value;
			state.sounds.push_back(kChoiceSound);
		} else if ((pressed & script::pad::b) != 0 && menu.cancels) {
			answer = kMenuCancelled;
		}
		if (!answer) {
			return false;
		}
		const std::uint16_t variable = menu.variable;
		state.menu.reset();
		return give(variable, *answer);
	}
	if (!state.yesNo) {
		return fail("31 waits for a YES/NO box that is not there");
	}
	YesNo &box = *state.yesNo;
	if ((pressed & (script::pad::up | script::pad::down)) != 0) {
		box.cursor = static_cast<std::uint8_t>(1 - box.cursor);
	}
	std::optional<std::uint16_t> answer;
	if ((pressed & script::pad::a) != 0) {
		answer = box.cursor;
	} else if ((pressed & script::pad::b) != 0) {
		answer = 1;
	}
	if (!answer) {
		return false;
	}
	const std::uint16_t variable = box.variable;
	state.yesNo.reset();
	return give(variable, *answer);
}

void addText(Commands &c) {
	for (const std::uint16_t message : {id::kAtOnce, id::kAtSpeed, id::kHurried}) {
		c.set(message, onMessage);
	}
	c.set(id::kCloseBox, onCloseBox);
	c.set(id::kSharedMenu, onMenu);
	c.set(id::kSceneMenu, onMenu);
	c.set(id::kRow, onRow);
	c.set(id::kRightEdge, onRightEdge);
	c.set(id::kShowMenu, onShowMenu);
	c.set(id::kYesNo, onYesNo);
	for (const std::uint16_t word :
		 {id::kNumber, id::kPlayerName, id::kPartnerName, id::kMoveName, id::kSpeciesName, id::kBank624}) {
		c.set(word, onWord);
	}
}

}  // namespace pt::frontier
