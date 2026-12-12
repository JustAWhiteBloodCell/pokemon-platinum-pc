// Saving and the save's records: what the engine does for each command (docs/design/script-runner.md).
// What each command does, with its evidence, is in docs/re/game-scripts.md.

#include <algorithm>
#include <array>
#include <format>
#include <string_view>
#include <utility>

#include "script/command_parts.h"
#include "script/movement.h"

namespace pt::script {

namespace {

Commands::Meaning look(bool on) {
	return [on](Machine &m) -> Result<Flow> {
		m.state().savingLook = on;
		m.context().until = Until::Frames;
		return Flow::Yield;
	};
}

// 659, 646, 647 and 648 (script-commands/600-699.md, Commands 659, 646, 647, 648 and 638): a variable out, which gets the
// command's event variable in kUndergroundCounts as it is. By the explainer's reading the Underground adds to each; a
// Hearthome person gives a reward when one reaches 100. 638: a variable out, which gets 1 when event variable
// kStoreVariable is at least kStoreVisitsNeeded, else 0.
struct UndergroundCount {
	Command command;
	std::uint16_t variable;
};
constexpr std::array<UndergroundCount, 4> kUndergroundCounts{{{Command::UndergroundCountA, 0x4049},
															  {Command::UndergroundCountB, 0x4054},
															  {Command::UndergroundCountC, 0x4047},
															  {Command::UndergroundCountD, 0x4048}}};
constexpr std::uint16_t kStoreVariable = 0x4042, kStoreVisitsNeeded = 5;

Result<Flow> fromVariable(Machine &m, std::uint16_t from, auto &&answer) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	auto held = variable(m.state(), from);
	if (!held) {
		return std::unexpected(held.error());
	}
	auto set = setVariable(m.state(), *out, answer(*held));
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

Result<Flow> onStoreVisits(Machine &m) {
	return fromVariable(m, kStoreVariable,
						[](std::uint16_t v) { return static_cast<std::uint16_t>(v >= kStoreVisitsNeeded ? 1 : 0); });
}

// 460 (script-commands/400-499.md, Command 461): the journal is given; the script goes on in the same step.
Result<Flow> onGiveJournal(Machine &m) {
	if (auto set = setFlag(m.state(), kJournalFlag, true); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

// 461 (script-commands/400-499.md, Command 461): five values, the first two a kind and a parameter. Without the journal
// it writes nothing.
Result<Flow> onAddJournal(Machine &m) {
	auto read = values<5>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	auto given = flag(m.state(), kJournalFlag);
	if (!given) {
		return std::unexpected(given.error());
	}
	if (!*given) {
		return Flow::Yield;
	}
	const std::array<std::uint16_t, 5> v = *read;
	const std::uint16_t kind = v[0];
	// The kinds kept as they are, and those kept with their parameter, as ranges (script-commands/400-499.md, Command
	// 461).
	using Kinds = std::array<std::array<std::uint16_t, 2>, 2>;
	constexpr Kinds kPlainKinds{{{16, 17}, {36, 40}}}, kParameterKinds{{{18, 19}, {21, 26}}};
	const auto within = [kind](const Kinds &ranges) {
		return std::ranges::any_of(ranges, [kind](const auto &r) { return kind >= r[0] && kind <= r[1]; });
	};
	const bool plain = within(kPlainKinds);
	const bool withParameter = within(kParameterKinds);
	if (!plain && !withParameter) {
		return Flow::Yield;
	}
	const std::uint32_t word = kind | (withParameter ? std::uint32_t{v[1]} << 16 : 0);
	constexpr std::uint32_t kKindBits = 0x3F;
	auto &list = m.state().journal;
	const auto used = std::ranges::find_if(list, [](std::uint32_t w) { return (w & kKindBits) == 0; });
	const std::size_t count = static_cast<std::size_t>(used - list.begin());
	if (count > 0 && list[count - 1] == word) {
		return Flow::Yield;
	}
	if (count < list.size()) {
		list[count] = word;
	} else {
		std::shift_left(list.begin(), list.end(), 1);
		list.back() = word;
	}
	return Flow::Yield;
}

// 566 (script-commands/500-599.md, Command 566). 566 and 696 (script-commands/500-599.md, Command 566): an entry of
// group 2 of the record's kind stays while its count is under 3; otherwise it, or the first free entry, takes the
// record.
Result<void> writeGroup2(ScriptState &s, const Record &r) {
	constexpr std::uint8_t kRenewAt = 3;
	auto &list = s.group2;
	auto at = std::ranges::find(list, r.kind, &Record::kind);
	if (at != list.end() && at->count < kRenewAt) {
		return {};
	}
	if (at == list.end()) {
		at = std::ranges::find(list, std::uint8_t{0}, &Record::kind);
	}
	if (at == list.end()) {
		return fail("with no free entry: what the game reuses is not known (O59)");
	}
	*at = r;
	return {};
}

Result<Flow> onAddRecord(Machine &m) {
	auto v = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!v) {
		return std::unexpected(v.error());
	}
	if (!m.input().date || !m.input().place) {
		return fail("566 needs the game clock's date and the zone's place");
	}
	constexpr std::uint8_t kKind = 6;
	if (auto put = writeGroup2(m.state(), Record{kKind, 0, *m.input().date, *v, *m.input().place}); !put) {
		return fail(std::format("566 {}", put.error().message));
	}
	return Flow::Continue;
}

// 780 (script-commands/700-799.md, Command 780): a record of kind kKind with value 1 and place 0, written as 566 writes
// its own.
Result<Flow> onAddRecord780(Machine &m) {
	if (!m.input().date) {
		return fail("780 needs the game clock's date");
	}
	constexpr std::uint8_t kKind = 0x19;
	constexpr std::uint16_t kValue = 1, kPlace = 0;
	if (auto put = writeGroup2(m.state(), Record{kKind, 0, *m.input().date, kValue, kPlace}); !put) {
		return fail(std::format("780 {}", put.error().message));
	}
	return Flow::Continue;
}

// 696 (script-commands/600-699.md, Command 696): a record of kind 10 of the party slot (a value), written as 566 writes
// its own.
Result<Flow> onRecordMember(Machine &m) {
	auto slot = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!slot) {
		return std::unexpected(slot.error());
	}
	if (!m.input().date || !m.input().memberNote) {
		return fail("696 needs the game clock's date and the party");
	}
	const std::optional<MemberNote> note = m.input().memberNote(*slot);
	if (!note) {
		return fail(std::format("696 records party slot {}, past the party", *slot));
	}
	constexpr std::uint8_t kKind = 10;
	Record r{kKind, 0, *m.input().date, note->species, 0};
	r.gender = note->gender;
	r.language = note->language;
	r.version = note->version;
	r.name = note->name;
	if (auto put = writeGroup2(m.state(), r); !put) {
		return fail(std::format("696 {}", put.error().message));
	}
	return Flow::Continue;
}

// 484 (script-commands/400-499.md, Command 484): `Input::frontierByte`, whole.
Result<Flow> onReadFrontierByte(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto byte = m.input().frontierByte;
	if (!byte) {
		return fail("484 needs the byte at save section 23 + 0xBDB ");
	}
	if (auto set = setVariable(m.state(), *out, *byte); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

namespace {
// The A that 709, 721, 725 and 732 take: 0-2; with 3 the game never goes on (script-commands/700-799.md, Commands 709
// and 721).
constexpr std::uint16_t kFrontierLevels = 3;
// The Factory's records: from 0x0A + 8A + 4B, the last streak at + 1 and the trades at + 3 (records-screen.md, The
// Battle Frontier's record); the Hall's last streak at 0x23 + 12A.
constexpr std::uint16_t kFactoryFirst = 0x0A, kFactoryPerLevel = 8, kFactoryPerMode = 4, kFactoryStreak = 1,
						kFactoryTrades = 3, kHallFirst = 0x23, kHallPerLevel = 12, kFactoryModes = 2;
// The Castle's records from 0x46 + 8A: the last streak at + 1 and points at + 2 made 0, + 5 to + 7 made 1; the
// Arcade's last streak at 0x5E + 2A + 1 (script-commands/700-799.md, Commands 725 and 732).
constexpr std::uint16_t kCastleFirst = 0x46, kCastlePerLevel = 8, kArcadeFirst = 0x5E, kArcadePerLevel = 2,
						kArcadeStreak = 1;
constexpr std::array<std::uint16_t, 2> kCastleZeroed{1, 2};
constexpr std::array<std::uint16_t, 3> kCastleOnes{5, 6, 7};

// Record `id` made 0, or 1 with `one`, whatever the save held.
void writeRecord(FrontierClears &clears, std::uint16_t id, bool one = false) {
	const auto bit = static_cast<std::uint8_t>(1 << id % 8);
	auto &set = one ? clears.ones : clears.records;
	auto &other = one ? clears.records : clears.ones;
	set[id / 8] = static_cast<std::uint8_t>(set[id / 8] | bit);
	other[id / 8] = static_cast<std::uint8_t>(other[id / 8] & ~bit);
}
void clearRecord(FrontierClears &clears, std::uint16_t id) { writeRecord(clears, id); }

// 725's and 732's one operand, A (a value).
Result<std::uint16_t> frontierLevel(Machine &m, std::uint16_t command) {
	auto level = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (level && *level >= kFrontierLevels) {
		return fail(std::format("{} {}: the game goes on only with A 0-2", command, *level));
	}
	return level;
}
}

// 709 A B (script-commands/700-799.md, Command 709): the Factory's last streak and trades for A and B, and its bit A +
// 4B.
Result<Flow> onClearFactoryStreak(Machine &m) {
	auto level = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!level) {
		return std::unexpected(level.error());
	}
	auto mode = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!mode) {
		return std::unexpected(mode.error());
	}
	if (*level >= kFrontierLevels || *mode >= kFactoryModes) {
		return fail(std::format("709 {} {}: the game goes on only with A 0-2 and B 0 or 1", *level, *mode));
	}
	FrontierClears &clears = m.state().frontierClears;
	const auto first = static_cast<std::uint16_t>(kFactoryFirst + kFactoryPerLevel * *level + kFactoryPerMode * *mode);
	clearRecord(clears, static_cast<std::uint16_t>(first + kFactoryStreak));
	clearRecord(clears, static_cast<std::uint16_t>(first + kFactoryTrades));
	clears.factory = static_cast<std::uint8_t>(clears.factory | 1 << (*level + kFactoryPerMode * *mode));
	return Flow::Continue;
}

// 721 A (script-commands/700-799.md, Command 721): the Hall's last streak for A, and its bit A.
Result<Flow> onClearHallStreak(Machine &m) {
	auto level = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!level) {
		return std::unexpected(level.error());
	}
	if (*level >= kFrontierLevels) {
		return fail(std::format("721 {}: the game goes on only with A 0-2", *level));
	}
	FrontierClears &clears = m.state().frontierClears;
	clearRecord(clears, static_cast<std::uint16_t>(kHallFirst + kHallPerLevel * *level));
	clears.hall = static_cast<std::uint8_t>(clears.hall | 1 << *level);
	return Flow::Continue;
}

namespace {
// 480's answer from the Tower's best streak and the bits of section 23 + 0x95C (script-commands/400-499.md, Command
// 480): three tiers of streak, each with a bit that ends the tier and a bit that picks the second answer.
struct StreakTier {
	std::uint16_t from;  // the streak the tier starts at
	std::uint8_t done, second;  // its bits of the marks
	std::uint16_t answer;  // with `second` set, answer + 3
};
constexpr std::array<StreakTier, 3> kStreakTiers{{{20, 13, 14, 1}, {50, 0, 2, 2}, {100, 1, 3, 3}}};
constexpr std::uint16_t kSecondAnswer = 3, kNoTier = 0;

std::uint16_t towerTier(std::uint16_t best, std::uint16_t marks) {
	const auto set = [&](std::uint8_t bit) { return (marks >> bit & 1) != 0; };
	if (std::ranges::all_of(kStreakTiers, [&](const StreakTier &t) { return set(t.done); })) {
		return kNoTier;
	}
	for (const StreakTier &t : kStreakTiers) {
		if (best < t.from) {
			return kNoTier;
		}
		if (!set(t.done)) {
			return static_cast<std::uint16_t>(t.answer + (set(t.second) ? kSecondAnswer : 0));
		}
	}
	return kNoTier;
}
}

// 480 (script-commands/400-499.md, Command 480): `towerTier` of `Input::towerBest` and `Input::frontierMarks`.
Result<Flow> onRankTowerStreak(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto best = m.input().towerBest, marks = m.input().frontierMarks;
	if (!best || !marks) {
		return fail("480 needs save section 23's u16 at + 0 and + 0x95C");
	}
	if (auto set = setVariable(m.state(), *out, towerTier(*best, *marks)); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

// 725 A (script-commands/700-799.md, Commands 725 and 732): the Castle's records for A, and its bit A.
Result<Flow> onClearCastleStreak(Machine &m) {
	constexpr std::uint16_t kCommand = 725;
	auto level = frontierLevel(m, kCommand);
	if (!level) {
		return std::unexpected(level.error());
	}
	FrontierClears &clears = m.state().frontierClears;
	const auto first = static_cast<std::uint16_t>(kCastleFirst + kCastlePerLevel * *level);
	for (const std::uint16_t at : kCastleZeroed) {
		writeRecord(clears, static_cast<std::uint16_t>(first + at));
	}
	for (const std::uint16_t at : kCastleOnes) {
		writeRecord(clears, static_cast<std::uint16_t>(first + at), true);
	}
	clears.castle = static_cast<std::uint8_t>(clears.castle | 1 << *level);
	return Flow::Continue;
}

// 732 A (script-commands/700-799.md, Commands 725 and 732): the Arcade's last streak for A, and its bit A.
Result<Flow> onClearArcadeStreak(Machine &m) {
	constexpr std::uint16_t kCommand = 732;
	auto level = frontierLevel(m, kCommand);
	if (!level) {
		return std::unexpected(level.error());
	}
	FrontierClears &clears = m.state().frontierClears;
	writeRecord(clears, static_cast<std::uint16_t>(kArcadeFirst + kArcadePerLevel * *level + kArcadeStreak));
	clears.arcade = static_cast<std::uint8_t>(clears.arcade | 1 << *level);
	return Flow::Continue;
}

// 702 (script-commands/700-799.md, Command 702): the flag counts here, the rest from `Input::savedStars`.
Result<Flow> onCountStars(Machine &m) {
	constexpr std::uint16_t kFirstAnyFlag = 0x968, kLastAnyFlag = 0x96C, kSavedMost = 3;
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto saved = m.input().savedStars;
	if (!saved || *saved > kSavedMost) {
		return fail("702 needs the Pokédex and save sections 12 and 23 (O67)");
	}
	std::uint16_t count = *saved;
	auto own = flag(m.state(), kFameFlag);
	if (!own) {
		return std::unexpected(own.error());
	}
	if (*own) {
		++count;
	}
	for (std::uint16_t n = kFirstAnyFlag; n <= kLastAnyFlag; ++n) {
		auto set = flag(m.state(), n);
		if (!set) {
			return std::unexpected(set.error());
		}
		if (*set) {
			++count;
			break;
		}
	}
	if (auto set = setVariable(m.state(), *out, count); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

// 568 (script-commands/500-599.md, Command 568).
Result<Flow> onRecordRoom(Machine &m) {
	auto kind = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	auto out = m.u16();
	if (!kind || !out) {
		return std::unexpected(!kind ? kind.error() : out.error());
	}
	constexpr std::uint8_t kRenewAt = 3;
	constexpr std::uint16_t kLastKind = 19;
	if (*kind == 0 || *kind > kLastKind) {
		return fail(std::format("568: kind {} is past the game's table", *kind));
	}
	const auto &list = m.state().group1;
	const auto same = [&](const Record &e) { return e.kind == *kind; };
	bool room = false;
	if (std::ranges::any_of(list, [&](const Record &e) { return same(e) && e.count == 0; })) {
		room = false;
	} else if (std::ranges::any_of(list, same)) {
		room = std::ranges::any_of(list, [&](const Record &e) { return same(e) && e.count >= kRenewAt; });
	} else {
		room = std::ranges::any_of(list, [](const Record &e) { return e.kind == 0 || e.count >= kRenewAt; });
	}
	std::uint16_t answer = room ? 1 : 0;
	if (room) {
		// Kind 6 answers whether the Pokétch is given; kind 9 whether section 14's record 0 is in use (as 302 asks).
		constexpr std::uint16_t kWatchKind = 6, kRecordKind = 9;
		if (*kind == kWatchKind) {
			answer = (m.state().watch & kWatchGiven) != 0 ? 1 : 0;
		} else if (*kind == kRecordKind) {
			const auto &used = m.input().usedRecords;
			if (!used) {
				return fail("568 of kind 9 asks for save section 14's records, and no save gives them here");
			}
			answer = static_cast<std::uint16_t>(*used & 1);
		} else if (const auto at = std::ranges::find(kGroup1Kinds, *kind); at != kGroup1Kinds.end()) {
			answer = m.state().kindBytes[static_cast<std::size_t>(at - kGroup1Kinds.begin())];
		}
	}
	if (auto set = setVariable(m.state(), *out, answer); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

Result<Flow> onMarkSection12(Machine &m) {
	constexpr std::uint16_t kFirst = 135, kSecond = 136;
	auto v = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!v) {
		return std::unexpected(v.error());
	}
	if (*v == kFirst || *v == kSecond) {
		m.state().section12Mark = true;
	}
	return Flow::Continue;
}

// 754 (script-commands/700-799.md, Command 754): tag 9, the rest cleared.
Result<Flow> onResetSpecialSlot(Machine &m) {
	constexpr std::uint8_t kTag = 9;
	std::array<std::uint8_t, kSpecialSlotSize> slot{};
	slot[0] = kTag;
	m.state().specialSlot = slot;
	return Flow::Continue;
}

// 302 and 303 (script-commands/300-399.md, Commands 302 and 303): the record's number as it is, then a variable, which
// gets 1 when that record of save section 14 (302) or of its second group (303) is in use; the script goes on next
// frame.
Result<Flow> recordInUse(Machine &m, std::uint16_t records, const std::optional<std::uint16_t> &used) {
	auto x = m.u16();
	auto out = x.and_then([&](std::uint16_t) { return m.u16(); });
	if (!out) {
		return std::unexpected(out.error());
	}
	if (*x >= records) {
		return fail(std::format("{} asks for record {} of save section 14, which has {}", m.command(), *x, records));
	}
	if (!used) {
		return fail(std::format("{} asks for save section 14's records, and no save gives them here", m.command()));
	}
	if (auto set = setVariable(m.state(), *out, (*used >> *x) & 1); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Yield;
}

// 447 (script-commands/400-499.md, Command 447): a variable, which gets 1 if the Day Care has an egg waiting, else 0.
Result<Flow> onEggWaiting(Machine &m) {
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	if (!m.input().eggWaiting) {
		return fail("447 asks for the Day Care's egg, and no save gives it here");
	}
	auto set = setVariable(m.state(), *out, *m.input().eggWaiting ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 594 (script-commands/500-599.md, Command 594): the PC's empty box slots, 18 boxes of 30 less those that hold a Pokémon.
Result<std::uint16_t> freeBoxSlotsAnswer(Machine &m) {
	constexpr std::uint16_t kBoxSlots = 18 * 30;
	if (!m.input().filledBoxSlots) {
		return fail("594 asks for the PC's boxes, and no save gives them here");
	}
	if (*m.input().filledBoxSlots > kBoxSlots) {
		return fail(std::format("594: {} filled box slots, past the {}", *m.input().filledBoxSlots, kBoxSlots));
	}
	return static_cast<std::uint16_t>(kBoxSlots - *m.input().filledBoxSlots);
}

// 514 (script-commands/500-599.md, Command 514): a byte; 0 starts a Great Marsh visit, 1 ends it, any other does nothing.
Result<Flow> onVisitMarsh(Machine &m) {
	constexpr std::uint8_t kStart = 0, kEnd = 1;
	auto mode = m.u8();
	if (!mode) {
		return std::unexpected(mode.error());
	}
	if (*mode != kStart && *mode != kEnd) {
		return Flow::Continue;
	}
	Marsh &marsh = m.state().marsh;
	if (*mode == kStart) {
		marsh.balls = kMarshBalls;
		marsh.record[kMarshVisiting] = 1;
		marsh.record[kMarshCatches] = 0;
	} else {
		marsh.balls = 0;
	}
	marsh.steps = 0;
	auto set = setFlag(m.state(), kMarshFlag, *mode == kStart);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 795 (script-commands/500-599.md, Command 795): the Great Marsh visit's catches.
Result<std::uint16_t> marshCatchesAnswer(Machine &m) {
	return std::uint16_t{m.state().marsh.record[kMarshCatches]};
}

// 727 (script-commands/700-799.md, Command 727): bit 0 of the byte at save section 10 + 0x74D. 726
// (script-commands/700-799.md, Command 726): with the extra save data not made, asks whoever keeps the save to make it
// and waits; with it made, does nothing.
Result<Flow> onMakeExtraSave(Machine &m) {
	if (!m.input().extraSaveMade) {
		return fail("726 makes the extra save data, and no save is given here");
	}
	if (*m.input().extraSaveMade) {
		return Flow::Continue;
	}
	m.state().extraSaveAsked = true;
	m.context().until = Until::ExtraSave;
	return Flow::Yield;
}

Result<std::uint16_t> extraSaveMadeAnswer(Machine &m) {
	if (!m.input().extraSaveMade) {
		return fail("727 asks for save section 10, and no save gives it here");
	}
	return std::uint16_t{*m.input().extraSaveMade ? std::uint16_t{1} : std::uint16_t{0}};
}

// 805 (script-commands/800-899.md, Command 805): 0 with the extra save data not made, else the count of species with a
// record in its chunk 0x20.
Result<std::uint16_t> hallSpeciesAnswer(Machine &m) {
	if (!m.input().extraSaveMade) {
		return fail("805 asks for save section 10, and no save gives it here");
	}
	if (!*m.input().extraSaveMade) {
		return std::uint16_t{0};
	}
	if (!m.input().hallSpecies) {
		return fail("805 counts the extra save data's records, and no save gives them here");
	}
	return *m.input().hallSpecies;
}

// 655 (script-commands/600-699.md, Command 655): a variable, which gets the Hall of Fame's entry count: 0 before the
// player first enters it (kFameFlag clear), else `Input::fameEntries`. The game loads the extra save data's chunk 0x20
// for it, and the script goes on kFrames later.
Result<Flow> onFameEntries(Machine &m) {
	constexpr std::uint16_t kFrames = 4;
	auto target = m.u16();
	if (!target) {
		return std::unexpected(target.error());
	}
	auto entered = flag(m.state(), kFameFlag);
	if (!entered) {
		return std::unexpected(entered.error());
	}
	if (*entered && !m.input().fameEntries) {
		return fail("655 counts the Hall of Fame's entries, and no save gives them here");
	}
	if (auto set = setVariable(m.state(), *target, *entered ? *m.input().fameEntries : std::uint16_t{0}); !set) {
		return std::unexpected(set.error());
	}
	m.context().until = Until::Frames;
	m.context().wait = kFrames - 1;
	return Flow::Yield;
}

// 574 (script-commands/500-599.md, Command 574): a mode, then what the mode takes; every mode goes on at once. 0, 7 and
// 8 load and drop the gift block, which the engine does not keep. 1 writes whether a gift waits, 2 its type, 3 whether
// it can be received; 4 asks whoever keeps the save to give it; 5 and 6 write the bank and entry of the line for a gift
// received and for one not. Modes 3-6 need a gift waiting, and a mode past 8 is refused.
Result<Flow> onMysteryGift(Machine &m) {
	enum Mode : std::uint16_t { Load, Waiting, Type, Receivable, Give, ReceivedLine, FailedLine, Drop, DropToo };
	auto mode = m.u16();
	if (!mode) {
		return std::unexpected(mode.error());
	}
	if (*mode > DropToo) {
		return fail(std::format("574 with mode {}: the modes are 0-{}", *mode, std::to_underlying(DropToo)));
	}
	if (*mode == Load || *mode == Drop || *mode == DropToo) {
		return Flow::Continue;
	}
	const auto &gift = m.input().mysteryGift;
	if (!gift) {
		return fail(std::format("574 mode {} needs the Mystery Gift waiting, and none is given", *mode));
	}
	if (*mode >= Receivable && gift->type == 0) {
		return fail(std::format("574 mode {}: no Mystery Gift waits", *mode));
	}
	if (*mode == Give) {
		m.state().mysteryGiftGiven = true;
		return Flow::Continue;
	}
	const auto write = [&m](std::uint16_t answer) -> Result<void> {
		auto out = m.u16();
		if (!out) {
			return std::unexpected(out.error());
		}
		return setVariable(m.state(), *out, answer);
	};
	Result<void> written;
	switch (*mode) {
	case Waiting:
		written = write(gift->type != 0 ? 1 : 0);
		break;
	case Type:
		written = write(gift->type);
		break;
	case Receivable:
		written = write(gift->receivable ? 1 : 0);
		break;
	case ReceivedLine:
		written = write(gift->receivedBank).and_then([&] { return write(gift->receivedEntry); });
		break;
	default:
		written = write(gift->failedBank).and_then([&] { return write(gift->failedEntry); });
		break;
	}
	if (!written) {
		return std::unexpected(written.error());
	}
	return Flow::Continue;
}

// 388 (script-commands/300-399.md, Command 388): a mode (a value): 0 asks for the player's pose at a berry tree and
// holds the script kTreePoseFrames; 1 asks for the usual form back and yields a frame. Other modes are refused.
Result<Flow> onTreePose(Machine &m) {
	auto mode = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!mode) {
		return std::unexpected(mode.error());
	}
	if (*mode > kTreePoseUsual) {
		return fail(std::format("388 with mode {}: the modes are 0 and 1", *mode));
	}
	m.state().treePose = static_cast<std::uint8_t>(*mode);
	m.context().until = Until::Frames;
	m.context().wait = *mode == kTreePoseCrouch ? kTreePoseFrames - 1 : 0;
	return Flow::Yield;
}

// 387 (script-commands/300-399.md, Command 387): an item (a value), the berry to plant in the tree the script runs for,
// asked of whoever keeps the save; the script goes on at once. The game takes any item; the engine refuses one that is
// not a berry, and more than kBerries at once.
Result<Flow> onPlantBerry(Machine &m) {
	auto item = m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!item) {
		return std::unexpected(item.error());
	}
	if (*item < kFirstBerryItem || *item >= kFirstBerryItem + kBerries) {
		return fail(std::format("387 with item {}: the berries are items {}-{}", *item, kFirstBerryItem,
								kFirstBerryItem + kBerries - 1));
	}
	auto &asked = m.state().berriesPlanted;
	if (asked.size() >= kBerries) {
		return fail(std::format("387: more than {} berries asked at once", kBerries));
	}
	asked.push_back(static_cast<std::uint8_t>(*item - kFirstBerryItem + 1));
	return Flow::Continue;
}

// 540 (script-commands/500-599.md, Command 540): a byte, the roaming Pokémon to start, asked of whoever keeps the save;
// the script goes on at once. The game asserts past 5; the engine refuses it, and more than kRoamers at once.
Result<Flow> onStartRoamer(Machine &m) {
	auto roamer = m.u8();
	if (!roamer) {
		return std::unexpected(roamer.error());
	}
	if (*roamer >= kRoamers) {
		return fail(std::format("540 with {}: the roaming Pokémon are 0-{}", *roamer, kRoamers - 1));
	}
	auto &asked = m.state().roamersStarted;
	if (asked.size() >= kRoamers) {
		return fail(std::format("540: more than {} roaming Pokémon asked at once", kRoamers));
	}
	asked.push_back(*roamer);
	return Flow::Continue;
}

// 596 (script-commands/500-599.md, Command 596): 1 when all 6 entries of save section 32 hold a Pokémon, else 0.
Result<std::uint16_t> transferFullAnswer(Machine &m) {
	if (!m.input().transferFull) {
		return fail("596 asks for save section 32, and no save gives it here");
	}
	return std::uint16_t{*m.input().transferFull ? std::uint16_t{1} : std::uint16_t{0}};
}

Result<Flow> onRecordUsed(Machine &m) {
	constexpr std::uint16_t kRecords = 11;
	return recordInUse(m, kRecords, m.input().usedRecords);
}

Result<Flow> onPhotoUsed(Machine &m) {
	constexpr std::uint16_t kPhotos = 5;
	const auto &photos = m.input().usedPhotos;
	return recordInUse(m, kPhotos, photos ? std::optional<std::uint16_t>{*photos} : std::nullopt);
}

// 557 (script-commands/500-599.md, Command 557): mode 1 sets the marks, mode 2 reads section 7's; another mode writes
// nothing, as the game does past its error routine.
Result<Flow> onSection7Mark(Machine &m) {
	auto mode = m.u8();
	auto target = mode.and_then([&](std::uint8_t) { return m.u16(); });
	if (!target) {
		return std::unexpected(target.error());
	}
	if (auto set = setVariable(m.state(), *target, 0); !set) {
		return fail(std::format("557: {}", set.error().message));
	}
	constexpr std::uint8_t kSetMode = 1, kReadMode = 2;
	if (*mode == kSetMode) {
		m.state().section7Mark = 1;
		m.state().profileMark = true;
	} else if (*mode == kReadMode) {
		if (auto set = setVariable(m.state(), *target, m.state().section7Mark); !set) {
			return std::unexpected(set.error());
		}
	}
	return Flow::Continue;
}

Result<Flow> onWriteSave(Machine &m) {
	auto target = m.u16();
	if (!target) {
		return std::unexpected(target.error());
	}
	if (auto known = variable(m.state(), *target); !known) {
		return fail(std::format("301: {}", known.error().message));
	}
	m.state().saveAsked = true;
	m.state().saveWritten = false;
	m.context().answer = *target;
	m.context().until = Until::Save;
	return Flow::Yield;
}

Result<Flow> onShowClock(Machine &m) {
	if (!m.state().windowOpen) {
		return fail("397 puts a clock in the message box, and no message box is open");
	}
	m.state().saveClock = true;
	m.context().until = Until::Frames;
	return Flow::Yield;
}

Result<Flow> onHideClock(Machine &m) {
	m.state().saveClock = false;
	return Flow::Continue;
}

Result<Flow> onGiveReply(Machine &m) {
	auto operand = m.u16();
	auto got = operand.and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!got) {
		return std::unexpected(got.error());
	}
	if (m.state().reply) {
		m.state().reply = *got;
	}
	return Flow::Continue;
}

Result<Flow> onPause(Machine &m) {
	auto operand = m.u16();
	auto count = operand.and_then([&](std::uint16_t o) { return value(m.state(), o); });
	if (!count) {
		return std::unexpected(count.error());
	}
	if (*count == 0) {
		return fail("400 0: a count of 0 is not known (O76)");
	}
	m.context().answer = *count;
	m.context().until = Until::Timer;
	return Flow::Yield;
}

Result<Flow> onShowSaveInfo(Machine &m) {
	m.state().saveInfo = true;
	m.context().until = Until::Frames;
	m.context().wait = kSaveInfoFrames - 1;
	return Flow::Yield;
}

Result<Flow> onHideSaveInfo(Machine &m) {
	m.state().saveInfo = false;
	return Flow::Continue;
}

// 466 (script-commands/400-499.md, Command 466): an accessory id and a count, both values; the count adds up to a cap.
Result<Flow> onGiveAccessory(Machine &m) {
	auto read = values<2>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const auto [id, count] = *read;
	if (id >= kAccessoryLimit) {
		return fail(std::format("466 with accessory {}: the game stops", id));
	}
	if (id < kAccessoryIds) {
		std::uint8_t &have = m.state().accessories[id];
		have = static_cast<std::uint8_t>(std::min<unsigned>(have + count, kAccessoryMax));
	}
	return Flow::Continue;
}

// 469 (script-commands/400-499.md, Command 469): a backdrop id, a value; a new one records how many were owned before it.
Result<Flow> onGiveBackdrop(Machine &m) {
	auto read = values<1>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const std::uint16_t id = (*read)[0];
	if (id >= kBackdropCount) {
		return fail(std::format("469 with backdrop {}: the game stops", id));
	}
	auto &backdrops = m.state().backdrops;
	if (backdrops[id] == kBackdropNotOwned) {
		backdrops[id] = static_cast<std::uint8_t>(
			std::ranges::count_if(backdrops, [](std::uint8_t b) { return b != kBackdropNotOwned; }));
	}
	return Flow::Continue;
}

// 608 (script-commands/600-699.md, Command 608): an event, a plain number; its points join the trainer score, up to a
// cap. 485 (script-commands/400-499.md, Command 485): game record n (a number) counts one more, up to its cap.
Result<Flow> onCountRecord(Machine &m) {
	auto id = m.u16();
	if (!id) {
		return std::unexpected(id.error());
	}
	if (*id >= kRecordCount) {
		return fail(std::format("485 counts record {:#x}, past the {:#x} records", *id, kRecordCount));
	}
	const std::span<const std::uint32_t> caps = m.input().recordCaps;
	if (caps.size() != kRecordCount) {
		return fail("485 needs the records' caps from the ARM9 code");
	}
	std::uint32_t &record = m.state().records[*id];
	record = std::uint64_t{record} + 1 < caps[*id] ? record + 1 : caps[*id];
	return Flow::Continue;
}

// Game record `id` gains `amount`, the sum taken in 32 bits, up to its cap; `command` names the asker.
Result<Flow> addToRecord(Machine &m, std::uint16_t command, std::uint16_t id, std::uint32_t amount) {
	if (id >= kRecordCount) {
		return fail(std::format("{} adds to record {:#x}, past the {:#x} records", command, id, kRecordCount));
	}
	const std::span<const std::uint32_t> caps = m.input().recordCaps;
	if (caps.size() != kRecordCount) {
		return fail(std::format("{} needs the records' caps from the ARM9 code", command));
	}
	std::uint32_t &record = m.state().records[id];
	const auto sum = static_cast<std::uint32_t>(record + amount);
	record = sum < caps[id] ? sum : caps[id];
	return Flow::Continue;
}

// 821 (script-commands/800-899.md, Command 821): game record n (a number) gains a 4-byte amount (a number).
Result<Flow> onAddToRecord(Machine &m) {
	auto id = m.u16();
	auto amount = id ? m.s32() : std::unexpected(id.error());
	if (!amount) {
		return std::unexpected(amount.error());
	}
	return addToRecord(m, 821, *id, static_cast<std::uint32_t>(*amount));
}

// 820 (script-commands/800-899.md, Command 820): game record n (a number) gains an amount (a value).
Result<Flow> onAddToRecordValue(Machine &m) {
	auto id = m.u16();
	if (!id) {
		return std::unexpected(id.error());
	}
	auto amount = values<1>(m);
	if (!amount) {
		return std::unexpected(amount.error());
	}
	return addToRecord(m, 820, *id, (*amount)[0]);
}

// 176 (script-commands/100-199.md, Command 176): no operands. Keeps whether this is the first clear (flag 0x964
// clear), sets flags 0x964 and 0x966, counts one more in record 0x49 and opens the game clear, which ends in the
// title and never goes back to the script.
Result<Flow> onGameClear(Machine &m) {
	constexpr std::uint16_t kChampionFlag = 0x966, kClearsRecord = 0x49;
	auto before = flag(m.state(), kFameFlag);
	if (!before) {
		return std::unexpected(before.error());
	}
	if (auto counted = addToRecord(m, 176, kClearsRecord, 1); !counted) {
		return counted;
	}
	for (const std::uint16_t raised : {kFameFlag, kChampionFlag}) {
		if (auto set = setFlag(m.state(), raised, true); !set) {
			return std::unexpected(set.error());
		}
	}
	m.state().firstClear = !*before;
	// The save after the scene keeps the clear (tools/harness/script_fame_write.py's run): the profile's mark, the
	// return point at the player's bed and the escape point outside the house, and ribbon field 25 on each member that
	// is not an egg.
	constexpr ReturnPoint kBedside{415, kNoReturnWarp, 4, 6, 0};
	constexpr EscapePoint kOutside{411, 116, 886};
	constexpr std::uint16_t kClearRibbonField = 25;
	m.state().clearMark = true;
	m.state().returnPoint = kBedside;
	m.state().escapePoint = kOutside;
	if (const auto &party = m.input().partySpecies) {
		for (std::size_t slot = 0; slot < party->size(); ++slot) {
			if ((*party)[slot] != 0) {
				m.state().ribbonsGiven.push_back(RibbonGiven{static_cast<std::uint8_t>(slot), kClearRibbonField});
			}
		}
	}
	m.state().screenFrames = 0;
	m.state().screen = Screen::GameClear;
	m.context().until = Until::Screen;
	return Flow::Yield;
}

Result<Flow> onAddScore(Machine &m, Command command) {
	auto event = m.u16();
	if (!event) {
		return std::unexpected(event.error());
	}
	const auto &points = m.input().scorePoints;
	if (points.empty()) {
		return fail(std::format("{} asks for the score's points, and no code is given here", command));
	}
	if (*event >= points.size()) {
		return fail(std::format("{} with event {}: past the points table", command, *event));
	}
	std::uint32_t &score = m.state().score;
	score = std::min(score + std::uint32_t{points[*event]}, kScoreMax);
	return Flow::Continue;
}

// 608 and 778 (script-commands/600-699.md, Commands 608 and 778): an event as written; its points go to the trainer
// score, capped.
Commands::Meaning addScore(Command command) {
	return [command](Machine &m) -> Result<Flow> { return onAddScore(m, command); };
}

// 595 (script-commands/500-599.md, Command 595): a value, 0 to start a timed run, 1 to end it. The end works out the
// bonus from the whole seconds the run took and adds kTimedRunEvent to the score; another value is refused.
Result<Flow> onTimedRun(Machine &m) {
	constexpr std::uint16_t kStart = 0, kEnd = 1;
	auto v = values<1>(m);
	if (!v) {
		return std::unexpected(v.error());
	}
	ScriptState &s = m.state();
	if ((*v)[0] == kStart) {
		s.timedRun = 0;
		return setFlag(s, kTimedRunFlag, true).transform([] { return Flow::Continue; });
	}
	if ((*v)[0] != kEnd) {
		return fail(std::format("595 with {}: only 0 and 1 are known", (*v)[0]));
	}
	const auto &points = m.input().scorePoints;
	if (points.size() <= kTimedRunEvent) {
		return fail("595 asks for the score's points, and no code is given here");
	}
	const std::uint64_t seconds =
		s.timedRun ? std::uint64_t{*s.timedRun} * kCyclesAFrame / kArm9Clock : std::uint64_t{kTimedRunSeconds};
	s.timeBonus = seconds < kTimedRunSeconds
					  ? static_cast<std::uint16_t>((kTimedRunSeconds - seconds) * kTimeBonusPerSecond)
					  : std::uint16_t{0};
	s.timedRun.reset();
	s.score = std::min(s.score + std::uint32_t{points[kTimedRunEvent]}, kScoreMax);
	return setFlag(s, kTimedRunFlag, false).transform([] { return Flow::Continue; });
}

// 624 (script-commands/600-699.md, Command 624): a value V, 0-3, then a byte: not 0 writes V's mark into variable
// kFirstMarkVariable + V, 0 writes 0 there.
Result<Flow> onSetEventMark(Machine &m) {
	auto v = values<1>(m);
	auto on = v ? m.u8() : std::unexpected(v.error());
	if (!on) {
		return std::unexpected(on.error());
	}
	const std::uint16_t which = (*v)[0];
	if (which >= kEventMarks.size()) {
		return fail(std::format("624 with {}: only 0-{} are known", which, kEventMarks.size() - 1));
	}
	const std::uint16_t value = *on != 0 ? kEventMarks[which] : std::uint16_t{0};
	if (auto set = setVariable(m.state(), static_cast<std::uint16_t>(kFirstMarkVariable + which), value); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

// 300, 301, 397-400, 600, 601, 705 and 706: the field menu's SAVE script (game-scripts.md, the SAVE script).
Result<std::uint16_t> saveStatusAnswer(Machine &m) {
	if (!m.input().saveStatus) {
		return fail("300 asks what saving would be, and no save is given here");
	}
	return std::uint16_t{*m.input().saveStatus};
}

// 133 (script-commands/100-199.md, Command 133): 1 with a free byte in section 12's store. Its two values change nothing.
Result<std::uint16_t> storeRoomAnswer(Machine &m) {
	if (auto unused = values<2>(m); !unused) {
		return std::unexpected(unused.error());
	}
	if (!m.input().storeRoom) {
		return fail("133 asks for save section 12, and no save is given here");
	}
	return std::uint16_t{*m.input().storeRoom};
}

// 586 (script-commands/500-599.md, Command 586): the count's low 20 bits, of which a variable keeps the low 16.
Result<std::uint16_t> section12CountAnswer(Machine &m) {
	constexpr std::uint32_t kCountBits = 0xFFFFF;
	if (!m.input().section12Count) {
		return fail("586 asks for save section 12, and no save is given here");
	}
	return static_cast<std::uint16_t>(*m.input().section12Count & kCountBits);
}

}  // namespace

void addSaveCommands(Commands &c) {
	c.set(Command::GiveJournal, onGiveJournal);
	c.set(Command::AddJournal, onAddJournal);
	c.set(Command::GiveAccessory, onGiveAccessory);
	c.set(Command::GiveBackdrop, onGiveBackdrop);
	c.set(Command::AddScore, addScore(Command::AddScore));
	c.set(Command::AddScoreToo, addScore(Command::AddScoreToo));
	c.set(Command::TimedRun, onTimedRun);
	c.set(Command::SetEventMark, onSetEventMark);
	c.set(Command::AddRecord, onAddRecord);
	c.set(Command::AddRecord780, onAddRecord780);
	c.set(Command::CountRecord, onCountRecord);
	c.set(Command::AddToRecord, onAddToRecord);
	c.set(Command::AddToRecordValue, onAddToRecordValue);
	c.set(Command::GameClear, onGameClear);
	c.set(Command::RecordMember, onRecordMember);
	c.set(Command::CountStars, onCountStars);
	c.set(Command::ReadFrontierByte, onReadFrontierByte);
	c.set(Command::RankTowerStreak, onRankTowerStreak);
	c.set(Command::ClearFactoryStreak, onClearFactoryStreak);
	c.set(Command::ClearHallStreak, onClearHallStreak);
	c.set(Command::ClearCastleStreak, onClearCastleStreak);
	c.set(Command::ClearArcadeStreak, onClearArcadeStreak);
	c.set(Command::RecordRoom, onRecordRoom);
	c.set(Command::MarkSection12, onMarkSection12);
	c.set(Command::ResetSpecialSlot, onResetSpecialSlot);
	c.set(Command::RecordUsed, onRecordUsed);
	c.set(Command::PhotoUsed, onPhotoUsed);
	c.set(Command::EggWaiting, onEggWaiting);
	for (const UndergroundCount count : kUndergroundCounts) {
		c.set(count.command, [count](Machine &m) {
			return fromVariable(m, count.variable, [](std::uint16_t v) { return v; });
		});
	}
	c.set(Command::StoreVisits, onStoreVisits);
	c.set(Command::Section7Mark, onSection7Mark);
	c.set(Command::SaveStatus, given(Command::SaveStatus, saveStatusAnswer));
	c.set(Command::StoreRoom, given(Command::StoreRoom, storeRoomAnswer));
	c.set(Command::FreeBoxSlots, given(Command::FreeBoxSlots, freeBoxSlotsAnswer));
	c.set(Command::ExtraSaveMade, given(Command::ExtraSaveMade, extraSaveMadeAnswer));
	c.set(Command::HallSpeciesCount, given(Command::HallSpeciesCount, hallSpeciesAnswer));
	c.set(Command::FameEntries, onFameEntries);
	c.set(Command::TransferFull, given(Command::TransferFull, transferFullAnswer));
	c.set(Command::StartRoamer, onStartRoamer);
	c.set(Command::PlantBerry, onPlantBerry);
	c.set(Command::TreePose, onTreePose);
	c.set(Command::MysteryGift, onMysteryGift);
	c.set(Command::MakeExtraSave, onMakeExtraSave);
	c.set(Command::VisitMarsh, onVisitMarsh);
	c.set(Command::MarshCatches, given(Command::MarshCatches, marshCatchesAnswer));
	c.set(Command::Section12Count, given(Command::Section12Count, section12CountAnswer));
	c.set(Command::WriteSave, onWriteSave);
	c.set(Command::ShowClock, onShowClock);
	c.set(Command::HideClock, onHideClock);
	c.set(Command::GiveReply, onGiveReply);
	c.set(Command::Pause, onPause);
	c.set(Command::WearSavingLook, look(true));
	c.set(Command::DropSavingLook, look(false));
	c.set(Command::ShowSaveInfo, onShowSaveInfo);
	c.set(Command::HideSaveInfo, onHideSaveInfo);
}

}  // namespace pt::script
