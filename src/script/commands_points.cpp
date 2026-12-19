// The Battle Frontier hub: the battle points, their box, the scratch cards' prizes and the link stand-in's place:
// what the engine does for each command (docs/design/script-runner.md). What each command does, with its evidence,
// is in script-commands/600-699.md (Commands 660-666), 700-799.md (Commands 738-740) and 800-899.md (Command 809).

#include <algorithm>
#include <array>
#include <format>

#include "script/command_parts.h"

namespace pt::script {

namespace {

// The most battle points the save keeps, and the game records 664 and 665 add to.
constexpr std::uint16_t kMostPoints = 9999;
constexpr std::uint16_t kPointsGainedRecord = 0x44, kPointsSpentRecord = 0x45;
// The points box's window in tiles, and the screen's, which the box with its frame (a tile all round) must fit.
constexpr std::uint16_t kPointsBoxColumns = 10, kPointsBoxRows = 2, kScreenColumns = 32, kScreenRows = 24;

// The points as this step left them; `command` names the asker when no save gives them.
Result<std::uint16_t> pointsNow(Machine &m, std::uint16_t command) {
	if (m.state().pointsNow) {
		return *m.state().pointsNow;
	}
	if (!m.input().battlePoints) {
		return fail(std::format("{} asks for the battle points, and no save is given", command));
	}
	return *m.input().battlePoints;
}

// 660: two bytes, the box's tile. The game draws it at once, with the points as they are then.
Result<Flow> onOpenPointsBox(Machine &m) {
	auto x = m.u8();
	auto y = x ? m.u8() : std::unexpected(x.error());
	if (!y) {
		return std::unexpected(y.error());
	}
	if (*x < 1 || *y < 1 || *x + kPointsBoxColumns + 1 > kScreenColumns || *y + kPointsBoxRows + 1 > kScreenRows) {
		return fail(std::format("660: a points box at tile ({}, {}) does not fit the screen", *x, *y));
	}
	m.state().pointsBox = ScriptState::MoneyBox{*x, *y, 0};
	return Flow::Continue;
}

// 661: the box goes. The game frees it again with none open; the engine fails.
Result<Flow> onClosePointsBox(Machine &m) {
	if (!m.state().pointsBox) {
		return fail("661 closes a points box, and none is open");
	}
	m.state().pointsBox.reset();
	return Flow::Continue;
}

// 662: the box shows the points as they are now.
Result<Flow> onRedrawPointsBox(Machine &m) {
	if (!m.state().pointsBox) {
		return fail("662 redraws a points box, and none is open");
	}
	++m.state().pointsBox->redraws;
	return Flow::Continue;
}

// 663: a variable gets the points.
Result<Flow> onReadPoints(Machine &m) {
	auto out = m.u16();
	auto points = out ? pointsNow(m, 663) : std::unexpected(out.error());
	if (!points) {
		return std::unexpected(points.error());
	}
	auto set = setVariable(m.state(), *out, *points);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 664 and 665: a value N joins its game record, then the points gain N up to kMostPoints, or lose it down to 0.
Result<Flow> changePoints(Machine &m, std::uint16_t command, std::uint16_t record, bool gain) {
	auto amount = values<1>(m);
	if (!amount) {
		return std::unexpected(amount.error());
	}
	auto points = pointsNow(m, command);
	if (!points) {
		return std::unexpected(points.error());
	}
	if (auto added = addToRecord(m, command, record, (*amount)[0]); !added) {
		return added;
	}
	const std::uint16_t n = (*amount)[0];
	m.state().pointsNow = gain ? static_cast<std::uint16_t>(std::min<std::uint32_t>(*points + n, kMostPoints))
							   : static_cast<std::uint16_t>(*points - std::min(*points, n));
	return Flow::Continue;
}

// 666: a value N, then a variable, which gets 1 if the points are at least N, else 0.
Result<Flow> onHasPoints(Machine &m) {
	auto amount = values<1>(m);
	auto out = amount ? m.u16() : std::unexpected(amount.error());
	auto points = out ? pointsNow(m, 666) : std::unexpected(out.error());
	if (!points) {
		return std::unexpected(points.error());
	}
	auto set = setVariable(m.state(), *out, *points >= (*amount)[0] ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 738: the cards' prizes, none won yet, then the screen, until whoever runs it closes it.
Result<Flow> onCardPick(Machine &m) {
	m.state().cardPrizes = ScriptState::CardPrizes{};
	m.state().screenFrames = 0;
	m.state().screen = Screen::CardPick;
	m.context().until = Until::Screen;
	return Flow::Yield;
}

// 739: the prizes go; the script goes on in the next frame (a `guess`).
Result<Flow> onFreeCardPrizes(Machine &m) {
	if (!m.state().cardPrizes) {
		return fail("739 frees the cards' prizes, and 738 gave none");
	}
	m.state().cardPrizes.reset();
	return Flow::Yield;
}

// 740: a value K, the card, then two variables, which get its item and count. The game checks no bound; the engine
// fails past the cards.
Result<Flow> onCardPrize(Machine &m) {
	auto card = values<1>(m);
	auto item = card ? m.u16() : std::unexpected(card.error());
	auto count = item ? m.u16() : std::unexpected(item.error());
	if (!count) {
		return std::unexpected(count.error());
	}
	if (!m.state().cardPrizes) {
		return fail("740 reads the cards' prizes, and 738 gave none");
	}
	if ((*card)[0] >= kCards) {
		return fail(std::format("740 reads card {}, past the {} cards", (*card)[0], kCards));
	}
	const ScriptState::CardPrizes prizes = *m.state().cardPrizes;
	auto set = setVariable(m.state(), *item, prizes.items[(*card)[0]]).and_then([&] {
		return setVariable(m.state(), *count, prizes.counts[(*card)[0]]);
	});
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 809's place for person 29 of zone 559 by the byte at save section 27 + 0xBA7: x, y, facing and movement kind;
// a byte past the table takes row 0.
constexpr std::array<std::array<std::uint16_t, 4>, 7> kStandInPlaces{{
	{47, 21, 0, 14},
	{47, 21, 0, 14},
	{72, 36, 0, 14},
	{72, 36, 0, 14},
	{37, 61, 1, 15},
	{25, 36, 0, 14},
	{59, 61, 1, 15},
}};

// 809: four variables get the stand-in's place.
Result<Flow> onLinkStandInPlace(Machine &m) {
	std::array<std::uint16_t, 4> outs{};
	for (std::uint16_t &out : outs) {
		auto read = m.u16();
		if (!read) {
			return std::unexpected(read.error());
		}
		out = *read;
	}
	if (!m.input().linkKind) {
		return fail("809 needs the byte at save section 27 + 0xBA7");
	}
	const std::size_t row = *m.input().linkKind < kStandInPlaces.size() ? *m.input().linkKind : 0;
	for (std::size_t i = 0; i < outs.size(); ++i) {
		if (auto set = setVariable(m.state(), outs[i], kStandInPlaces[row][i]); !set) {
			return std::unexpected(set.error());
		}
	}
	return Flow::Continue;
}

}  // namespace

void addPointsCommands(Commands &c) {
	c.set(Command::OpenPointsBox, onOpenPointsBox);
	c.set(Command::ClosePointsBox, onClosePointsBox);
	c.set(Command::RedrawPointsBox, onRedrawPointsBox);
	c.set(Command::ReadPoints, onReadPoints);
	c.set(Command::AddPoints, [](Machine &m) { return changePoints(m, 664, kPointsGainedRecord, true); });
	c.set(Command::TakePoints, [](Machine &m) { return changePoints(m, 665, kPointsSpentRecord, false); });
	c.set(Command::HasPoints, onHasPoints);
	c.set(Command::CardPick, onCardPick);
	c.set(Command::FreeCardPrizes, onFreeCardPrizes);
	c.set(Command::CardPrize, onCardPrize);
	c.set(Command::LinkStandInPlace, onLinkStandInPlace);
}

}  // namespace pt::script
