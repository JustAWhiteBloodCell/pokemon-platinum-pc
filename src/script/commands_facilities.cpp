// The Battle Hall's, Castle's and Arcade's counters: what the engine does for each command (docs/design/script-runner.md).
// What each command does, with its evidence, is in script-commands/700-799.md (Commands 716, 722 and 729; 720, 724 and
// 731; 734) and 800-899.md (Command 804; Commands 806 and 810).

#include <algorithm>
#include <array>
#include <format>
#include <numeric>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "script/command_parts.h"
#include "script/tower_records.h"

namespace pt::script {

namespace {

// 0 single, 1 double, 2 multi.
constexpr std::uint16_t kBattleKinds = 3, kDoubleKind = 1, kMultiKind = 2;
constexpr std::uint16_t kHallStreak = 0x23, kHallSpecies = 0x24, kHallPerKind = 12;
constexpr std::uint8_t kHallLevel = 30, kFacilityLevel = 100;

// The modes of 716, 722 and 729 (the operand as written).
enum class CounterMode : std::uint16_t { CanEnter = 0, StreakGoesOn = 1, StreakSpecies = 2, ClearStreak = 3, PickTeam = 4 };

// One facility's part in its counter's command.
struct Counter {
	std::uint16_t command;
	Result<bool> (*canEnter)(Machine &m, std::uint16_t v);
	// Its bits of save section 23, those cleared and those set since.
	std::optional<std::uint8_t> Input::*saved;
	std::uint8_t FrontierClears::*cleared;
	std::uint8_t FrontierClears::*set;
	bool species;  // mode 2 is made
	void (*clear)(FrontierClears &clears, std::uint16_t kind);
	TeamPickAsk (*pick)(std::uint16_t v);
};

// The party's members that are no egg and of no barred species, as (species, level).
Result<std::vector<std::pair<std::uint16_t, std::uint8_t>>> ableMembers(Machine &m, std::uint16_t command) {
	const auto &species = m.input().partySpecies;
	const auto &levels = m.input().partyLevels;
	const auto barred = m.input().frontierBanned;
	if (!species || !levels || species->size() != levels->size() || barred.empty()) {
		return fail(std::format("{} 0 needs the party's species and levels and the species the Frontier bars", command));
	}
	std::vector<std::pair<std::uint16_t, std::uint8_t>> able;
	for (std::size_t i = 0; i < species->size(); ++i) {
		if ((*species)[i] != 0 && !std::ranges::contains(barred, (*species)[i])) {
			able.emplace_back((*species)[i], (*levels)[i]);
		}
	}
	return able;
}

// The Hall takes `v` members of level 30 or more; for 2, two of them of one species.
Result<bool> canEnterHall(Machine &m, std::uint16_t v) {
	constexpr std::uint16_t kPair = 2;
	auto able = ableMembers(m, 716);
	if (!able) {
		return std::unexpected(able.error());
	}
	std::erase_if(*able, [](const auto &member) { return member.second < kHallLevel; });
	if (v != kPair) {
		return able->size() >= v;
	}
	std::set<std::uint16_t> seen;
	return std::ranges::any_of(*able, [&](const auto &member) { return !seen.insert(member.first).second; });
}

// The Castle and the Arcade take 2, 3 or 4 members of different species, whatever they hold: 4 for a value that is
// neither 2 nor 3, with at least that many members.
template <std::uint16_t command> Result<bool> canEnterFacility(Machine &m, std::uint16_t v) {
	constexpr std::uint16_t kFewest = 2, kMost = 4;
	auto able = ableMembers(m, command);
	if (!able) {
		return std::unexpected(able.error());
	}
	std::set<std::uint16_t> species;
	for (const auto &member : *able) {
		species.insert(member.first);
	}
	return able->size() >= v && species.size() >= (v < kFewest || v > kMost ? kMost : v);
}

TeamPickAsk pickForHall(std::uint16_t v) {
	return {static_cast<std::uint8_t>(v == kDoubleKind ? 2 : 1), kFacilityLevel, kHallLevel, TeamRule::Hall};
}
TeamPickAsk pickForFacility(std::uint16_t v) {
	return {static_cast<std::uint8_t>(v < kMultiKind ? 3 : 2), kFacilityLevel, 0, TeamRule::Facility};
}

constexpr Counter kHallCounter{716,	 canEnterHall,		&Input::hallBits, &FrontierClears::hall, nullptr,
							   true, clearHallStreak, pickForHall};
constexpr Counter kCastleCounter{722,	canEnterFacility<722>, &Input::castleBits, &FrontierClears::castle,
								 &FrontierClears::castleSet, false, clearCastleStreak, pickForFacility};
constexpr Counter kArcadeCounter{729,	canEnterFacility<729>, &Input::arcadeBits, &FrontierClears::arcade,
								 &FrontierClears::arcadeSet, false, clearArcadeStreak, pickForFacility};

// Whether the streak of `kind` goes on: its bit of the save's byte, with what this play cleared and set.
Result<bool> streakGoesOn(Machine &m, const Counter &c, std::uint16_t kind) {
	const auto saved = m.input().*c.saved;
	if (!saved) {
		return fail(std::format("{} 1 needs the save's Battle Frontier bits", c.command));
	}
	const FrontierClears &clears = m.state().frontierClears;
	const unsigned bits = (*saved & ~unsigned{clears.*c.cleared}) | (c.set != nullptr ? clears.*c.set : 0u);
	return (bits >> kind & 1) != 0;
}

// 716, 722 and 729: a mode as written, a value V and a variable, which modes 3 and 4 leave alone. Mode 4 opens the party
// screen to pick a team, which 720, 724 or 731 then reads.
template <const Counter &c> Result<Flow> onCounter(Machine &m) {
	auto mode = m.u16();
	auto given = mode ? values<1>(m) : std::unexpected(mode.error());
	auto out = given ? m.u16() : std::unexpected(given.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto answer = [&](std::uint16_t v) -> Result<Flow> {
		auto set = setVariable(m.state(), *out, v);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	};
	const std::uint16_t v = (*given)[0];
	const auto which = static_cast<CounterMode>(*mode);
	const bool ofKind = which == CounterMode::StreakGoesOn || which == CounterMode::StreakSpecies ||
						which == CounterMode::ClearStreak;
	if (ofKind && v >= kBattleKinds) {
		return fail(std::format("{} {} with kind {}: the records with a friend are not played", c.command, *mode, v));
	}
	switch (which) {
	case CounterMode::CanEnter: {
		auto can = c.canEnter(m, v);
		return can ? answer(*can ? 1 : 0) : std::unexpected(can.error());
	}
	case CounterMode::StreakGoesOn: {
		auto on = streakGoesOn(m, c, v);
		return on ? answer(*on ? 1 : 0) : std::unexpected(on.error());
	}
	case CounterMode::StreakSpecies: {
		if (!c.species) {
			break;
		}
		auto species = frontierRecordOf(m.state(), m.input(), static_cast<std::uint8_t>(kHallSpecies + kHallPerKind * v),
									 std::to_string(c.command));
		return species ? answer(*species) : std::unexpected(species.error());
	}
	case CounterMode::ClearStreak:
		c.clear(m.state().frontierClears, v);
		return Flow::Continue;
	case CounterMode::PickTeam:
		m.state().teamPickScreen = c.pick(v);
		m.state().teamPick.reset();
		m.context().until = Until::TeamPick;
		return Flow::Yield;
	}
	return fail(std::format("{} in mode {}: the game has no such mode", c.command, *mode));
}

// 720, 724 and 731: `count` variables, which get the party slots picked in mode 4, 0 past the last; with the screen left
// the first gets kNotPicked and the others stay. The picks are dropped.
template <std::uint16_t command, std::size_t count> Result<Flow> onTeamPicked(Machine &m) {
	constexpr std::uint16_t kNotPicked = 0xFF;
	std::array<std::uint16_t, count> outs{};
	for (std::uint16_t &out : outs) {
		auto read = m.u16();
		if (!read) {
			return std::unexpected(read.error());
		}
		out = *read;
	}
	const auto picks = std::exchange(m.state().teamPick, std::nullopt);
	if (!picks) {
		return fail(std::format("{} reads a team, and no party screen closed before it", command));
	}
	for (std::size_t i = 0; i < (picks->empty() ? 1 : count); ++i) {
		const std::uint16_t slot = picks->empty() ? kNotPicked : i < picks->size() ? (*picks)[i] : std::uint8_t{0};
		if (auto set = setVariable(m.state(), outs[i], slot); !set) {
			return std::unexpected(set.error());
		}
	}
	return Flow::Continue;
}

// The Hall's cells: null with the extra save data not made.
Result<const HallCells *> hallCells(Machine &m, std::uint16_t command) {
	if (!m.input().extraSaveMade || m.input().hallCells == nullptr) {
		return fail(std::format("{} needs the extra save data, and no save gives it here", command));
	}
	return *m.input().extraSaveMade ? m.input().hallCells : nullptr;
}

// The wins in single battles over the species but the last.
std::uint32_t singleWins(const HallCells &cells) {
	return std::accumulate(cells[0].begin(), cells[0].begin() + kHallCounted, std::uint32_t{0});
}

// 734: a kind of battle and a name group (values), then variables for the answer, the first row shown and the cursor's
// row in the window; lists the group's species with a win in that kind, then bank 361's entry 12 (kMenuCancelled), and
// waits as 774 does. With the extra save data not made only the last row is there.
Result<Flow> onHallSpeciesList(Machine &m) {
	constexpr std::uint16_t kChoiceTexts = 361, kQuitEntry = 12;
	constexpr std::uint8_t kX = 20, kY = 1;
	auto asked = values<2>(m);
	auto answer = asked ? m.u16() : std::unexpected(asked.error());
	auto topIn = answer ? m.u16() : std::unexpected(answer.error());
	auto rowIn = topIn ? m.u16() : std::unexpected(topIn.error());
	if (!rowIn) {
		return std::unexpected(rowIn.error());
	}
	const auto [kind, group] = *asked;
	const auto groups = m.input().nameGroups;
	if (groups.empty()) {
		return fail("734 needs the Pokédex's name groups");
	}
	if (kind >= kHallKinds || group >= groups.size()) {
		return fail(std::format("734 with kind {} and group {}: the game has {} and {}", kind, group, kHallKinds,
								groups.size()));
	}
	auto cells = hallCells(m, 734);
	auto topNow = cells ? variable(m.state(), *topIn) : std::unexpected(cells.error());
	auto rowNow = topNow ? variable(m.state(), *rowIn) : std::unexpected(topNow.error());
	auto set = rowNow ? setVariable(m.state(), *answer, kMenuAsking) : std::unexpected(rowNow.error());
	if (!set) {
		return std::unexpected(set.error());
	}
	Menu menu{kX, kY, 0, true, *answer, kChoiceTexts, {}, false, 0};
	for (const std::uint16_t species : groups[group]) {
		if (*cells != nullptr && species < kHallCells && (**cells)[kind][species] != 0) {
			menu.options.push_back(MenuOption{species, species});
		}
	}
	menu.options.push_back(MenuOption{kQuitEntry, kMenuCancelled});
	const std::size_t count = menu.options.size(), rows = std::min<std::size_t>(count, kListRows);
	if (count > kSpeciesListMost || *topNow > count - rows || *rowNow >= rows) {
		return fail(std::format("734: row {} from {} lies outside a list of {} shown {} at a time", *rowNow, *topNow,
								count, rows));
	}
	menu.list = menu.shown = menu.speciesNames = true;
	menu.top = static_cast<std::uint8_t>(*topNow);
	menu.cursor = static_cast<std::uint8_t>(*topNow + *rowNow);
	menu.keptIn = std::array<std::uint16_t, 2>{*topIn, *rowIn};
	m.context().answer = menu.variable;
	m.context().until = Until::Menu;
	m.state().menu = std::move(menu);
	return Flow::Yield;
}

// 806: a variable, which gets the single battles' wins, at most kMostTold.
Result<std::uint16_t> hallWinsAnswer(Machine &m) {
	constexpr std::uint32_t kMostTold = 10000;
	auto cells = hallCells(m, 806);
	if (!cells) {
		return std::unexpected(cells.error());
	}
	return static_cast<std::uint16_t>(*cells != nullptr ? std::min(singleWins(**cells), kMostTold) : 0);
}

// 810: a variable, which gets 1 when the Hall's single streak is exactly kLeaderStreak, else 0.
Result<std::uint16_t> hallLeaderAnswer(Machine &m) {
	constexpr std::uint16_t kLeaderStreak = 50;
	auto streak = frontierRecordOf(m.state(), m.input(), kHallStreak, "810");
	if (!streak) {
		return std::unexpected(streak.error());
	}
	return std::uint16_t{*streak == kLeaderStreak ? std::uint16_t{1} : std::uint16_t{0}};
}

// 804: four bytes, message buffers, then the variables P (how many rows of the reward table are paid) and R. Pays the
// battle points of each row from P on that the single wins T reach, and moves P past them. The buffers get T, the last
// row's wins paid now (the first's with none), the next row's and the points paid; with a win and every row paid before, only T.
// Past the last row the game reads beyond its table for the next row's wins; the engine gives the last row's.
Result<Flow> onHallRewards(Machine &m) {
	enum Answer : std::uint16_t { NoWins = 0, Paid = 1, NoneNew = 2, AllPaid = 3 };
	std::array<std::uint8_t, 4> buffers{};
	for (std::uint8_t &n : buffers) {
		auto read = m.u8();
		if (!read) {
			return std::unexpected(read.error());
		}
		n = *read;
	}
	auto paidIn = m.u16();
	auto out = paidIn ? m.u16() : std::unexpected(paidIn.error());
	auto paid = out ? variable(m.state(), *paidIn) : std::unexpected(out.error());
	auto cells = paid ? hallCells(m, 804) : std::unexpected(paid.error());
	if (!cells) {
		return std::unexpected(cells.error());
	}
	const auto answer = [&](std::uint16_t v) -> Result<Flow> {
		auto set = setVariable(m.state(), *out, v);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	};
	if (*cells == nullptr) {
		return answer(NoWins);
	}
	const auto rows = m.input().hallRewards;
	if (rows.empty()) {
		return fail("804 needs the Battle Hall's reward table");
	}
	if (std::ranges::any_of(buffers, [](std::uint8_t n) { return n >= bufferCount; })) {
		return fail(std::format("804: a message buffer past the {} kept", bufferCount));
	}
	const auto tell = [&](std::size_t i, std::uint32_t number) {
		m.state().buffers[buffers[i]] = Text::PaddedNumber;
		m.state().bufferNumbers[buffers[i]] =
			BufferNumber{number, static_cast<std::uint8_t>(std::to_string(number).size()), NumberPad::None};
	};
	const std::uint32_t total = singleWins(**cells);
	tell(0, total);
	if (total != 0 && *paid >= rows.size()) {
		return answer(AllPaid);
	}
	std::uint32_t points = 0;
	std::size_t next = *paid;
	for (; next < rows.size() && rows[next].wins <= total; ++next) {
		points += rows[next].points;
	}
	tell(1, rows[next == *paid ? 0 : next - 1].wins);
	tell(2, rows[std::min(next, rows.size() - 1)].wins);
	tell(3, points);
	if (points != 0) {
		auto added = addBattlePoints(m.state(), m.input(), static_cast<std::uint16_t>(points), "804");
		auto moved = added ? setVariable(m.state(), *paidIn, static_cast<std::uint16_t>(next)) : added;
		return moved ? answer(Paid) : std::unexpected(moved.error());
	}
	return answer(total == 0 ? NoWins : NoneNew);
}

}  // namespace

void addFacilityCommands(Commands &c) {
	c.set(Command::HallCounter, onCounter<kHallCounter>);
	c.set(Command::CastleCounter, onCounter<kCastleCounter>);
	c.set(Command::ArcadeCounter, onCounter<kArcadeCounter>);
	c.set(Command::HallTeamPicked, onTeamPicked<720, 2>);
	c.set(Command::CastleTeamPicked, onTeamPicked<724, 3>);
	c.set(Command::ArcadeTeamPicked, onTeamPicked<731, 3>);
	c.set(Command::HallSpeciesList, onHallSpeciesList);
	c.set(Command::HallRewards, onHallRewards);
	c.set(Command::HallWins, given(Command::HallWins, hallWinsAnswer));
	c.set(Command::HallLeaderStreak, given(Command::HallLeaderStreak, hallLeaderAnswer));
}

}  // namespace pt::script
