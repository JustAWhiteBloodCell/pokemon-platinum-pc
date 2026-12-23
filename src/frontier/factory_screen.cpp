// The Battle Factory's rental and swap screens' rules (frontier-factory.md, The screens): the keys move a cursor over
// the balls, open a ball's small menu, take or give a Pokémon and confirm; on close the answers go to
// FactoryWork::picks. The screens' pictures and the SUMMARY row's summary page are not made (O243).

#include <algorithm>
#include <array>
#include <format>

#include "frontier/commands.h"

namespace pt::frontier {

namespace {

// The answers a closed screen gives, all six of W + 0x4DC; nullopt while it stays open.
using Answers = std::array<std::uint16_t, kFactoryRentals>;
using Closed = std::optional<Answers>;

// The rows of a ball's small menu, and the swap side's box: the foe side's BACK, then CANCEL; the player side's
// CANCEL.
enum MenuRow : std::uint8_t { kSummary = 0, kTake = 1, kCloseMenu = 2, kMenuRows = 3 };
constexpr std::uint8_t kYes = 0, kNo = 1;
constexpr std::uint8_t kPlayerCancel = kFactoryTeam, kFoeBack = kFactoryTeam, kFoeCancel = kFactoryTeam + 1;
constexpr std::uint8_t kPlayerStops = kFactoryTeam + 1, kFoeStops = kFactoryTeam + 2;

bool pressed(std::uint16_t keys, std::uint16_t key) {
	return (keys & key) != 0;
}

// The cursor over `stops` places, one step a press, wrapping: the rental's left and right; the swap's d-pad.
void moveCursor(std::uint8_t &cursor, std::uint8_t stops, std::uint16_t keys, std::uint16_t back, std::uint16_t on) {
	if (pressed(keys, back)) {
		cursor = static_cast<std::uint8_t>((cursor + stops - 1) % stops);
	} else if (pressed(keys, on)) {
		cursor = static_cast<std::uint8_t>((cursor + 1) % stops);
	}
}

// A two-row YES/NO's or the three-row menu's cursor: up and down, held at the ends.
void moveRow(std::uint8_t &row, std::uint8_t rows, std::uint16_t keys) {
	if (pressed(keys, script::pad::up) && row > 0) {
		--row;
	} else if (pressed(keys, script::pad::down) && row + 1 < rows) {
		++row;
	}
}

// How many the rental takes: 3 for modes 0 and 1 (singles and doubles), 2 for the others (the explainer's reading).
std::uint8_t rentalsTaken(const FactoryWork &w) {
	constexpr std::uint8_t kSinglesModes = 2, kMultiTeam = 2;
	return w.mode < kSinglesModes ? static_cast<std::uint8_t>(kFactoryTeam) : kMultiTeam;
}

bool taken(const FactoryScreenState &s, std::uint8_t slot) {
	return std::find(s.picks.begin(), s.picks.begin() + s.taken, slot) != s.picks.begin() + s.taken;
}

void dropLast(FactoryScreenState &s) {
	if (s.taken > 0) {
		s.picks[--s.taken] = 0;
	}
}

using Step = Closed (*)(FactoryScreenState &, const FactoryWork &, std::uint16_t);

// The row of balls. Rental: left and right over the six; A opens the ball's menu; B gives back the last taken.
// Swap: the d-pad over the player's three and CANCEL; A opens the menu or, on CANCEL, asks; B asks.
Closed onChoose(FactoryScreenState &s, const FactoryWork &, std::uint16_t keys) {
	if (s.kind == FactoryScreen::Rental) {
		moveCursor(s.cursor, kFactoryRentals, keys, script::pad::left, script::pad::right);
		if (pressed(keys, script::pad::a)) {
			s.step = ScreenStep::Menu;
			s.row = kSummary;
		} else if (pressed(keys, script::pad::b)) {
			dropLast(s);
		}
		return std::nullopt;
	}
	moveCursor(s.cursor, kPlayerStops, keys, script::pad::left | script::pad::up,
			   script::pad::right | script::pad::down);
	if (pressed(keys, script::pad::a) && s.cursor != kPlayerCancel) {
		s.step = ScreenStep::Menu;
		s.row = kSummary;
	} else if (pressed(keys, script::pad::a | script::pad::b)) {
		s.step = ScreenStep::Cancel;
		s.cancelFrom = ScreenStep::Choose;
		s.row = kYes;
	}
	return std::nullopt;
}

// A ball's menu: SUMMARY, then RENT (REMOVE on a ball taken) or EXCHANGE, then CANCEL; B closes it. SUMMARY's page
// is not made, so it closes the menu too.
Closed onMenu(FactoryScreenState &s, const FactoryWork &w, std::uint16_t keys) {
	moveRow(s.row, kMenuRows, keys);
	if (pressed(keys, script::pad::b) || (pressed(keys, script::pad::a) && s.row != kTake)) {
		s.step = ScreenStep::Choose;
		return std::nullopt;
	}
	if (!pressed(keys, script::pad::a)) {
		return std::nullopt;
	}
	s.step = ScreenStep::Choose;
	if (s.kind == FactoryScreen::Swap) {
		s.picks[0] = s.cursor;
		s.step = ScreenStep::Foe;
		s.cursor = 0;
	} else if (taken(s, s.cursor)) {
		const auto at = std::find(s.picks.begin(), s.picks.begin() + s.taken, s.cursor);
		std::copy(at + 1, s.picks.begin() + s.taken, at);
		dropLast(s);
	} else {
		s.picks[s.taken++] = s.cursor;
		if (s.taken == rentalsTaken(w)) {
			s.step = ScreenStep::Confirm;
			s.row = kYes;
		}
	}
	return std::nullopt;
}

// The rental's "Are you OK with the chosen Pokémon?": YES closes with the slots taken in order; NO or B gives back
// the last one taken.
Closed onConfirm(FactoryScreenState &s, const FactoryWork &, std::uint16_t keys) {
	moveRow(s.row, 2, keys);
	if (pressed(keys, script::pad::a) && s.row == kYes) {
		Answers answers{};
		std::copy(s.picks.begin(), s.picks.begin() + s.taken, answers.begin());
		return answers;
	}
	if (pressed(keys, script::pad::a | script::pad::b)) {
		dropLast(s);
		s.step = ScreenStep::Choose;
	}
	return std::nullopt;
}

// The swap's foe side: the d-pad over the foe's three, BACK and CANCEL; A on a ball asks "accept?", BACK goes back
// to the player's side, CANCEL and B ask "cancel the trade?".
Closed onFoe(FactoryScreenState &s, const FactoryWork &, std::uint16_t keys) {
	moveCursor(s.cursor, kFoeStops, keys, script::pad::left | script::pad::up, script::pad::right | script::pad::down);
	if (pressed(keys, script::pad::a) && s.cursor < kFoeBack) {
		s.step = ScreenStep::Accept;
		s.row = kYes;
	} else if (pressed(keys, script::pad::a) && s.cursor == kFoeBack) {
		s.step = ScreenStep::Choose;
		s.cursor = s.picks[0];
	} else if (pressed(keys, script::pad::a | script::pad::b)) {
		s.step = ScreenStep::Cancel;
		s.cancelFrom = ScreenStep::Foe;
		s.row = kYes;
	}
	return std::nullopt;
}

// "Will you accept this Pokémon?": YES closes with the player's slot given and the foe's taken; NO or B goes back.
Closed onAccept(FactoryScreenState &s, const FactoryWork &, std::uint16_t keys) {
	moveRow(s.row, 2, keys);
	if (pressed(keys, script::pad::a) && s.row == kYes) {
		return Answers{s.picks[0], s.cursor};
	}
	if (pressed(keys, script::pad::a | script::pad::b)) {
		s.step = ScreenStep::Foe;
	}
	return std::nullopt;
}

// "Cancel the Pokémon trade?": YES closes with no swap; NO or B goes back to the side it was asked from.
Closed onCancel(FactoryScreenState &s, const FactoryWork &, std::uint16_t keys) {
	moveRow(s.row, 2, keys);
	if (pressed(keys, script::pad::a) && s.row == kYes) {
		return Answers{kNoSwap, kNoSwap};
	}
	if (pressed(keys, script::pad::a | script::pad::b)) {
		s.step = s.cancelFrom;
	}
	return std::nullopt;
}

constexpr std::array<Step, 6> kSteps = {onChoose, onMenu, onConfirm, onFoe, onAccept, onCancel};
static_assert(kSteps.size() == static_cast<std::size_t>(ScreenStep::Cancel) + 1);

}  // namespace

Result<bool> stepFactoryScreen(State &state, std::uint16_t keys) {
	if (!state.factoryScreen) {
		return true;
	}
	if (!state.factory) {
		return std::unexpected(Error{"a Factory screen is open without the Factory's work block"});
	}
	FactoryScreenState &s = *state.factoryScreen;
	const auto step = static_cast<std::size_t>(s.step);
	if (step >= kSteps.size() || s.taken > s.picks.size()) {
		return std::unexpected(Error{std::format("a Factory screen is at a bad step {}", step)});
	}
	const Closed closed = kSteps[step](s, *state.factory, keys);
	if (!closed) {
		return false;
	}
	state.factory->picks = *closed;
	state.factoryScreen.reset();
	return true;
}

}  // namespace pt::frontier
