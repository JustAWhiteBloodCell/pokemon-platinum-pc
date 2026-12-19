// The journal, game records, the trainer score and the game clear: what the engine does for each command
// (docs/design/script-runner.md).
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


// 567's topics (script-commands/500-599.md, Command 567): K 1 to kTopics. The rows whose builder writes a record,
// those that copy their record from the bytes 568 gives (kGroup1Kinds), and those whose word mode 0 prepares.
constexpr std::uint16_t kTopics = 19;
constexpr std::array<std::uint16_t, 4> kNoRecordTopics{1, 3, 5, 8};
constexpr std::uint16_t kNoRecordTopic12 = 12, kLeadTopic = 4;
constexpr std::array<std::uint16_t, 4> kUnknownWordTopics{6, 13, 14, 19};
constexpr std::uint16_t kInterviewBank = 0x26D, kTopicMessageBase = 2, kInterviewEvent = 3;
constexpr std::uint16_t kWordMode = 0, kAnswerMode = 1;

// A group 1 or group 2 entry (script-commands/500-599.md, Commands 566 and 567): one of the record's kind stays while
// its count is under 3; else it, the first free entry, or the first entry at count 3 or more takes the record; else
// nothing is written.
void writeGroup(std::array<Record, kGroupEntries> &list, const Record &r) {
	constexpr std::uint8_t kRenewAt = 3;
	auto at = std::ranges::find(list, r.kind, &Record::kind);
	if (at != list.end()) {
		if (at->count >= kRenewAt) {
			*at = r;
		}
		return;
	}
	at = std::ranges::find(list, std::uint8_t{0}, &Record::kind);
	if (at == list.end()) {
		at = std::ranges::find_if(list, [](const Record &e) { return e.count >= kRenewAt; });
	}
	if (at != list.end()) {
		*at = r;
	}
}

// The species of the party's first member that is not an egg, which topic 4 names.
Result<std::uint16_t> leadSpecies(Machine &m) {
	if (m.input().partySpecies) {
		for (const std::uint16_t species : *m.input().partySpecies) {
			if (species != 0) {
				return species;
			}
		}
	}
	return fail("567 topic 4 names the party's lead, and no party is given here");
}

// 567 (script-commands/500-599.md, Command 567): a mode (a raw u16) and a topic K (a value). Mode 0: two variables,
// which get the interviewer's bank and K's question (K + 2); topic 4 puts the first party member that is not an egg's
// species name in buffer 0. Mode 1: two values, the answer P and one not used; the topic's record goes in group 1
// and the score gets event 3's points.
Result<Flow> onInterview(Machine &m) {
	auto mode = m.u16();
	auto topic = mode.and_then([&](std::uint16_t) { return m.u16(); }).and_then([&](std::uint16_t o) {
		return value(m.state(), o);
	});
	if (!topic) {
		return std::unexpected(topic.error());
	}
	if (*topic == 0 || *topic > kTopics) {
		return fail(std::format("567: topic {} is not one of 1-{}", *topic, kTopics));
	}
	ScriptState &s = m.state();
	if (*mode == kWordMode) {
		auto bankOut = m.u16();
		auto questionOut = bankOut.and_then([&](std::uint16_t) { return m.u16(); });
		if (!questionOut) {
			return std::unexpected(questionOut.error());
		}
		if (std::ranges::contains(kUnknownWordTopics, *topic)) {
			return fail(std::format("567: topic {}'s word is not known (O193)", *topic));
		}
		if (*topic == kLeadTopic) {
			auto lead = leadSpecies(m);
			if (!lead) {
				return std::unexpected(lead.error());
			}
			s.buffers[0] = Text::SpeciesName;
			s.bufferValues[0] = *lead;
		}
		auto set = setVariable(s, *bankOut, kInterviewBank).and_then([&] {
			return setVariable(s, *questionOut, static_cast<std::uint16_t>(*topic + kTopicMessageBase));
		});
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	}
	if (*mode != kAnswerMode) {
		return fail(std::format("567: mode {} is not 0 or 1", *mode));
	}
	auto answer = values<2>(m);
	if (!answer) {
		return std::unexpected(answer.error());
	}
	const auto &points = m.input().scorePoints;
	if (points.size() <= kInterviewEvent || !m.input().date) {
		return fail("567 needs the score's points and the game clock's date");
	}
	if (!std::ranges::contains(kNoRecordTopics, *topic) && *topic != kNoRecordTopic12) {
		Record r{static_cast<std::uint8_t>(*topic), 0, *m.input().date};
		r.answer = (*answer)[0];
		if (*topic == kLeadTopic) {
			auto lead = leadSpecies(m);
			if (!lead) {
				return std::unexpected(lead.error());
			}
			r.value = *lead;
		}
		writeGroup(s.group1, r);
		// A topic that copies 568's bytes uses them up, whether or not its record was written.
		if (const auto at = std::ranges::find(kGroup1Kinds, *topic); at != kGroup1Kinds.end()) {
			s.kindBytes[static_cast<std::size_t>(at - kGroup1Kinds.begin())] = 0;
		}
	}
	s.score = std::min(s.score + std::uint32_t{points[kInterviewEvent]}, kScoreMax);
	return Flow::Continue;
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
	writeGroup(m.state().group2, Record{kKind, 0, *m.input().date, *v, *m.input().place});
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
	writeGroup(m.state().group2, Record{kKind, 0, *m.input().date, kValue, kPlace});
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
	writeGroup(m.state().group2, r);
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

}  // namespace

// Game record `id` gains `amount`, the sum taken in 32 bits, up to its cap; `who` names the asker.
Result<void> addToRecord(ScriptState &s, const Input &in, std::string_view who, std::uint16_t id, std::uint32_t amount) {
	if (id >= kRecordCount) {
		return fail(std::format("{} adds to record {:#x}, past the {:#x} records", who, id, kRecordCount));
	}
	const std::span<const std::uint32_t> caps = in.recordCaps;
	if (caps.size() != kRecordCount) {
		return fail(std::format("{} needs the records' caps from the ARM9 code", who));
	}
	std::uint32_t &record = s.records[id];
	const auto sum = static_cast<std::uint32_t>(record + amount);
	record = sum < caps[id] ? sum : caps[id];
	return {};
}

Result<Flow> addToRecord(Machine &m, std::uint16_t command, std::uint16_t id, std::uint32_t amount) {
	auto added = addToRecord(m.state(), m.input(), std::to_string(command), id, amount);
	return added ? Result<Flow>(Flow::Continue) : std::unexpected(added.error());
}

// Score event `event`'s points join the trainer score, up to kScoreMax.
Result<void> addScoreEvent(ScriptState &s, const Input &in, std::string_view who, std::uint16_t event) {
	const auto &points = in.scorePoints;
	if (points.empty()) {
		return fail(std::format("{} asks for the score's points, and no code is given here", who));
	}
	if (event >= points.size()) {
		return fail(std::format("{} with event {}: past the points table", who, event));
	}
	s.score = std::min(s.score + std::uint32_t{points[event]}, kScoreMax);
	return {};
}

Result<Flow> addScoreEvent(Machine &m, std::uint16_t command, std::uint16_t event) {
	auto added = addScoreEvent(m.state(), m.input(), std::to_string(command), event);
	return added ? Result<Flow>(Flow::Continue) : std::unexpected(added.error());
}

namespace {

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
	return addScoreEvent(m, static_cast<std::uint16_t>(command), *event);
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

}  // namespace

// 783 (script-commands/700-799.md, Command 783): a kind (a value) and a variable, which gets 1 when the villa's item
// of that kind can be ordered: for kind 14 one of five variables at 2 or more, for the kinds of kRecordOrders each of
// their records at its least; any other kind, 1.
Result<std::uint16_t> villaOrderAnswer(Machine &m) {
	struct RecordOrder {
		std::uint16_t kind;
		std::initializer_list<std::uint8_t> records;
		std::uint32_t least;
	};
	static constexpr std::uint16_t kPrintsKind = 14, kGold = 2;
	static constexpr std::array<std::uint16_t, 5> kPrintVariables{0x404F, 0x4050, 0x4051, 0x4052, 0x4053};
	static const std::array<RecordOrder, 6> kRecordOrders{{{13, {0x1D, 0x3C, 0x3D, 0x3E, 0x3F}, 1},
														  {15, {0x49}, 10},
														  {16, {0x39}, 50},
														  {17, {4}, 50},
														  {18, {0x0B}, 30},
														  {20, {0}, 300000}}};
	auto kind = values<1>(m);
	if (!kind) {
		return std::unexpected(kind.error());
	}
	const std::uint16_t k = (*kind)[0];
	if (k == kPrintsKind) {
		return std::ranges::any_of(kPrintVariables, [&](std::uint16_t v) { return value(m.state(), v).value_or(0) >= kGold; })
				   ? 1
				   : 0;
	}
	const auto order = std::ranges::find(kRecordOrders, k, &RecordOrder::kind);
	if (order == kRecordOrders.end()) {
		return 1;
	}
	return std::ranges::all_of(order->records, [&](std::uint8_t r) { return m.state().records[r] >= order->least; }) ? 1 : 0;
}

// 636 (script-commands/600-699.md, Command 636): a mode (raw), then a value. Save section 27's Amity Square record
// (+0xB56): mode 0, a party slot, fills it from that member and marks it filled, the byte 568 gives for kind 13;
// modes 1 and 2 put an item or an accessory in it. Only the mark has a reader here (568), so only it is kept.
Result<Flow> onStrollRecord(Machine &m) {
	constexpr std::uint16_t kWalked = 0, kLastMode = 2, kStrollKind = 13;
	auto mode = m.u16();
	auto v = mode.and_then([&](std::uint16_t) { return values<1>(m); });
	if (!v) {
		return std::unexpected(v.error());
	}
	if (*mode > kLastMode) {
		return fail(std::format("636: mode {}", *mode));
	}
	if (*mode == kWalked) {
		const auto at = std::ranges::find(kGroup1Kinds, kStrollKind);
		m.state().kindBytes[static_cast<std::size_t>(at - kGroup1Kinds.begin())] = 1;
	}
	return Flow::Continue;
}

void addRecordCommands(Commands &c) {
	c.set(Command::VillaOrder, given(Command::VillaOrder, villaOrderAnswer));
	c.set(Command::GiveJournal, onGiveJournal);
	c.set(Command::AddJournal, onAddJournal);
	c.set(Command::AddScore, addScore(Command::AddScore));
	c.set(Command::Interview, onInterview);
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
	c.set(Command::StrollRecord, onStrollRecord);
}

}  // namespace pt::script
