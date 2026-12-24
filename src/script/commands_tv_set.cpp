// Command 565, the TV set: the programme of the quarter hour, its greeting, the slot's watched mark and the filler
// (docs/re/script-commands/500-599.md, Command 565).

#include <algorithm>
#include <bit>
#include <format>

#include "script/command_parts.h"

namespace pt::script {

namespace {

enum class TvMode : std::uint16_t { State = 0, Line = 1, Watched = 2, Topic = 3, Filler = 4, Choice = 5, NextTopic = 6 };

// Mode 0's answers.
constexpr std::uint16_t kTvWatched = 0, kTvFourShown = 1, kTvNoneShown = 2, kTvSomeShown = 3;
// Mode 1: the greeting's bank, the lines each programme has in it, and K's lines.
constexpr std::uint16_t kGreetingBank = 622, kLinesPerProgramme = 7;
constexpr std::uint16_t kKGreeting = 0, kKBeforeItem = 1, kKFourShown = 2, kKNothingLeft = 3;
constexpr std::uint16_t kFirstItemLine = 3, kLaterItemLine = 4, kFourShownLine = 5, kNothingLeftLine = 6;
// The greeting's line by the hour: 0 from 4 to 9, 1 from 10 to 16, else 2.
constexpr std::uint8_t kMorningFrom = 4, kDayFrom = 10, kEveningFrom = 17;
// The groups whose items are records the save keeps (1 to 3); 4 and 5 need none.
constexpr std::uint8_t kLastRecordGroup = 3;
// Mode 4: the filler's bank and its lines, each with the condition that allows it.
constexpr std::uint16_t kFillerBank = 623;
constexpr std::uint16_t kMarkFlags = 0x9B0;  // mark n is flag kMarkFlags + n
// The open item for the items TV shows (programmes 7 to 9 and records).
constexpr int kTvOpenItem = 271;
constexpr std::uint16_t kGameClearFlag = 0x964;
constexpr std::uint16_t kRegionalSeenAll = 210;
constexpr int kFiveBadges = 5;

enum class Allows : std::uint8_t { Always, Mark, Badges, SinnohSeen, National, Cleared, Never };
struct FillerLine {
	Allows allows;
	std::uint8_t mark = 0;
};
constexpr std::array<FillerLine, 35> kFiller{{
	{Allows::Always},		{Allows::Always},	   {Allows::Always},	   {Allows::Always},	   {Allows::Always},
	{Allows::Mark, 7},		{Allows::Mark, 2},	   {Allows::Mark, 10},	   {Allows::Mark, 10},	   {Allows::Mark, 11},
	{Allows::Mark, 11},		{Allows::Mark, 11},	   {Allows::Mark, 11},	   {Allows::Mark, 11},	   {Allows::Mark, 11},
	{Allows::Badges},		{Allows::Badges},	   {Allows::Mark, 9},	   {Allows::SinnohSeen},   {Allows::Cleared},
	{Allows::Cleared},		{Allows::SinnohSeen},  {Allows::Mark, 11},	   {Allows::Mark, 11},	   {Allows::National},
	{Allows::National},		{Allows::Never},	   {Allows::Never},		   {Allows::Cleared},	   {Allows::Mark, 17},
	{Allows::Mark, 17},		{Allows::Mark, 17},	   {Allows::Mark, 17},	   {Allows::Mark, 9},	   {Allows::Mark, 9},
}};

Result<std::uint16_t> valueOperand(Machine &m) {
	return m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
}

Result<void> setTwo(Machine &m, std::uint16_t a, std::uint16_t b) {
	auto outA = m.u16();
	auto outB = outA ? m.u16() : std::unexpected(outA.error());
	if (!outB) {
		return std::unexpected(outB.error());
	}
	if (auto set = setVariable(m.state(), *outA, a); !set) {
		return set;
	}
	return setVariable(m.state(), *outB, b);
}

std::size_t shownCount(const ScriptState &s) {
	return static_cast<std::size_t>(std::ranges::count_if(s.tvShown, [](std::uint8_t item) { return item != 0; }));
}

Result<bool> allowed(Machine &m, const FillerLine &line) {
	const Input &in = m.input();
	switch (line.allows) {
	case Allows::Always: return true;
	case Allows::Never: return false;
	case Allows::Mark: return flag(m.state(), static_cast<std::uint16_t>(kMarkFlags + line.mark));
	case Allows::Cleared: return flag(m.state(), kGameClearFlag);
	case Allows::Badges:
		if (!in.badges) {
			return fail("565's filler asks for the badges, and no save is given");
		}
		return std::popcount(*in.badges) >= kFiveBadges;
	case Allows::SinnohSeen:
		if (!in.regionalSeen) {
			return fail("565's filler asks for the Pokédex, and none is given");
		}
		return *in.regionalSeen == kRegionalSeenAll;
	case Allows::National: return in.nationalDex;
	}
	return false;
}

// Mode 4: one of the lines allowed, by the main MT's draw modulo their count.
Result<Flow> filler(Machine &m) {
	std::array<std::uint16_t, kFiller.size()> lines{};
	std::size_t count = 0;
	for (std::size_t i = 0; i < kFiller.size(); ++i) {
		auto ok = allowed(m, kFiller[i]);
		if (!ok) {
			return std::unexpected(ok.error());
		}
		if (*ok) {
			lines[count++] = static_cast<std::uint16_t>(i);
		}
	}
	const auto &draws = m.input().mainDraws;
	if (m.state().mainDraws >= draws.size()) {
		return fail("565's filler draws from the main MT, and play gives no draw");
	}
	const std::uint16_t line = lines[draws[m.state().mainDraws] % count];
	if (auto set = setTwo(m, kFillerBank, line); !set) {
		return std::unexpected(set.error());
	}
	++m.state().mainDraws;
	return Flow::Continue;
}

// 565 (500-599.md, Command 565): a raw mode, then its operands; every mode goes on in the same frame.
Result<Flow> onTvSet(Machine &m) {
	auto mode = m.u16();
	if (!mode) {
		return std::unexpected(mode.error());
	}
	const auto &tv = m.input().tv;
	if (!tv) {
		return fail("565 asks for the TV's programme, and play gives no clock");
	}
	ScriptState &s = m.state();
	if (s.tvSlot != tv->slot) {  // a new quarter hour: nothing shown, not watched
		s.tvSlot = tv->slot;
		s.tvShown = {};
		s.tvWatched = false;
	}
	switch (static_cast<TvMode>(*mode)) {
	case TvMode::State: {
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		const std::size_t shown = shownCount(s);
		const std::uint16_t answer = s.tvWatched			  ? kTvWatched
									 : shown == 0			  ? kTvNoneShown
									 : shown == s.tvShown.size() ? kTvFourShown
															  : kTvSomeShown;
		auto set = setVariable(s, *out, answer);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	}
	case TvMode::Line: {
		auto k = valueOperand(m);
		if (!k) {
			return std::unexpected(k.error());
		}
		std::uint16_t line = 0;
		switch (*k) {
		case kKGreeting: {
			const std::uint8_t hour = m.input().hour.value_or(0);
			line = hour >= kMorningFrom && hour < kDayFrom ? 0 : hour >= kDayFrom && hour < kEveningFrom ? 1 : 2;
			break;
		}
		case kKBeforeItem: line = shownCount(s) == 0 ? kFirstItemLine : kLaterItemLine; break;
		case kKFourShown: line = kFourShownLine; break;
		case kKNothingLeft: line = kNothingLeftLine; break;
		default: return fail(std::format("565 mode 1: K {} is past 3", *k));
		}
		auto set = setTwo(m, kGreetingBank, static_cast<std::uint16_t>(kLinesPerProgramme * (tv->programme - 1) + line));
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	}
	case TvMode::Watched: s.tvWatched = true; return Flow::Continue;
	case TvMode::Filler: return filler(m);
	case TvMode::NextTopic: {
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		if (tv->group > kLastRecordGroup) {
			return fail(std::format("565 mode 6: programme {} has items with no records, which play does not show yet "
									"(O{})", tv->programme, kTvOpenItem));
		}
		auto set = setVariable(s, *out, 0);  // play keeps no TV records: nothing to choose, and no draw
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	}
	case TvMode::Topic: return fail(std::format("565 mode 3: play shows no TV item yet (O{})", kTvOpenItem));
	case TvMode::Choice: return fail("565 mode 5: no script of the game uses it");
	}
	return fail(std::format("565: mode {} is past 6", *mode));
}

}  // namespace

void addTvSetCommands(Commands &c) { c.set(Command::TvSet, onTvSet); }

}  // namespace pt::script
