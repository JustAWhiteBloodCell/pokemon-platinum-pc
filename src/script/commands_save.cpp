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

// 659, 646, 647 and 648 (script-commands/600-699.md, Commands 659, 646, 647, 648 and 638): a variable out, which gets
// the command's event variable in kUndergroundCounts as it is. By the explainer's reading the Underground adds to each;
// a Hearthome person gives a reward when one reaches 100. 638: a variable out, which gets 1 when event variable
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

// 799 (script-commands/700-799.md, Command 799): no operands. The special slot's u16s at + 8, + 0xA and + 0xC become 0,
// 227 (script-commands/200-299.md, Command 227): two variables, which get today's swarm's zone and species.
Result<Flow> onTodaysSwarm(Machine &m) {
	auto zone = m.u16();
	auto species = zone.and_then([&](std::uint16_t) { return m.u16(); });
	if (!species) {
		return std::unexpected(species.error());
	}
	if (!m.input().swarm) {
		return fail("227 reads today's swarm, and no save or encounter data is given here");
	}
	auto set = setVariable(m.state(), *zone, (*m.input().swarm)[0]).and_then([&] {
		return setVariable(m.state(), *species, (*m.input().swarm)[1]);
	});
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 539 (script-commands/500-599.md, Command 539): no operands; sets the save's swarm mark.
Result<Flow> onStartSwarms(Machine &m) {
	m.state().swarmsStarted = true;
	return Flow::Continue;
}

// whatever its tag; it fails where no slot is given.
Result<Flow> onClearSlotWords(Machine &m) {
	constexpr std::size_t kFirst = 8, kEnd = 14;
	auto &slot = m.state().specialSlot;
	if (!slot) {
		return fail("799 clears words of save section 10's special slot, and none is given here");
	}
	std::fill(slot->begin() + kFirst, slot->begin() + kEnd, std::uint8_t{0});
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

// 447 (script-commands/400-499.md, Command 447): a variable, which gets 1 if the Day
// Care has an egg waiting, else 0.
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

// 594 (script-commands/500-599.md, Command 594): the PC's empty box slots, 18 boxes of 30 less those that hold a
// Pokémon.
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

// 514 (script-commands/500-599.md, Command 514): a byte; 0 starts a Great Marsh visit, 1 ends it, any other does
// nothing.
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
// record in its extra block 1 (saves.md, Extra block 1).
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

// 304 (script-commands/300-399.md, Command 304): a word (a value) for record 0 of save section 14, which whoever keeps
// the save writes; the game writes it whether the record is in use or not.
Result<Flow> onGiftWord(Machine &m) {
	auto word = values<1>(m);
	if (!word) {
		return std::unexpected(word.error());
	}
	m.state().giftWord = (*word)[0];
	return Flow::Continue;
}

// 690 (script-commands/600-699.md, Command 690): the field's people into save section 11, as a save writes them. The
// engine's saves write no people there but the player's record (O211), so the script only goes on.
Result<Flow> onSavePeople(Machine &) { return Flow::Continue; }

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

// 466 (script-commands/400-499.md, Command 466): an accessory id and a count, both values; the count adds up to the
// id's cap (accessoryCap).
Result<Flow> onGiveAccessory(Machine &m) {
	auto read = values<2>(m);
	if (!read) {
		return std::unexpected(read.error());
	}
	const auto [id, count] = *read;
	if (id >= kAccessoryIds) {
		return fail(std::format("466 with accessory {}: the game stops", id));
	}
	std::uint8_t &have = m.state().accessories[id];
	have = static_cast<std::uint8_t>(std::min<unsigned>(have + count, accessoryCap(id)));
	return Flow::Continue;
}

// 620 (script-commands/600-699.md, Command 620): a variable, which gets one of accessories 0x22-0x31 with room for
// one more (accessoryCap), picked by one field draw mod how many have room; 0xFFFF and no draw when none has.
Result<Flow> onRandomAccessory(Machine &m) {
	constexpr std::uint16_t kFirst = 0x22, kKinds = 16, kNone = 0xFFFF;
	auto out = m.u16();
	if (!out) {
		return std::unexpected(out.error());
	}
	std::vector<std::uint16_t> room;
	for (std::uint16_t id = kFirst; id < kFirst + kKinds; ++id) {
		if (unsigned{m.state().accessories[id]} + 1 <= accessoryCap(id)) {
			room.push_back(id);
		}
	}
	std::uint16_t picked = kNone;
	if (!room.empty()) {
		auto draw = fieldDraw(m, "620");
		if (!draw) {
			return std::unexpected(draw.error());
		}
		picked = room[*draw % room.size()];
	}
	auto set = setVariable(m.state(), *out, picked);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 467 (script-commands/400-499.md, Command 467): an accessory id and a count (values), then a variable, which gets 1
// when the case has room for that many more (accessoryCap), else 0. Goes on at once.
Result<Flow> onAccessoryRoom(Machine &m) {
	auto read = values<2>(m);
	auto out = read ? m.u16() : std::unexpected(read.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	const auto [id, count] = *read;
	if (id >= kAccessoryIds) {
		return fail(std::format("467 with accessory {}: not run in the game", id));
	}
	const bool room = unsigned{m.state().accessories[id]} + count <= accessoryCap(id);
	if (auto set = setVariable(m.state(), *out, room ? 1 : 0); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

// 470 (script-commands/400-499.md, Command 470): a backdrop id (a value), then a variable, which gets 1 when the
// backdrop is owned, else 0. Goes on at once.
Result<Flow> onBackdropOwned(Machine &m) {
	auto read = values<1>(m);
	auto out = read ? m.u16() : std::unexpected(read.error());
	if (!out) {
		return std::unexpected(out.error());
	}
	const std::uint16_t id = (*read)[0];
	if (id >= kBackdropCount) {
		return fail(std::format("470 with backdrop {}: the game stops", id));
	}
	if (auto set = setVariable(m.state(), *out, m.state().backdrops[id] != kBackdropNotOwned ? 1 : 0); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

// 469 (script-commands/400-499.md, Command 469): a backdrop id, a value; a new one records how many were owned before
// it.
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

// 300, 301, 397-400, 600, 601, 705 and 706: the field menu's SAVE script (game-scripts.md, the SAVE script).
Result<std::uint16_t> saveStatusAnswer(Machine &m) {
	if (!m.input().saveStatus) {
		return fail("300 asks what saving would be, and no save is given here");
	}
	return std::uint16_t{*m.input().saveStatus};
}

// Whether section 12's store has a byte at 0 after the bytes 131 put there this step.
Result<bool> storeHasRoom(Machine &m, Command command) {
	if (!m.input().storeFree) {
		return fail(std::format("{} asks for save section 12, and no save is given here", static_cast<int>(command)));
	}
	return *m.input().storeFree > m.state().storeAdds.size();
}

// 133 (script-commands/100-199.md, Command 133): 1 with a free byte in section 12's store. Its two values change
// nothing.
Result<std::uint16_t> storeRoomAnswer(Machine &m) {
	auto room = values<2>(m).and_then([&](auto) { return storeHasRoom(m, Command::StoreRoom); });
	if (!room) {
		return std::unexpected(room.error());
	}
	return std::uint16_t{*room};
}

// 131 (script-commands/100-199.md, Command 131): the low byte of its first value goes in the store's first byte at 0,
// and the variable gets 1; with none at 0 it gets 0 and nothing changes. The second value changes nothing. A byte of
// 0 leaves the store as it was.
Result<std::uint16_t> storeAddAnswer(Machine &m) {
	constexpr std::uint16_t kByte = 0xFF;
	auto read = values<2>(m);
	auto room = read.and_then([&](auto) { return storeHasRoom(m, Command::StoreAdd); });
	if (!room) {
		return std::unexpected(room.error());
	}
	const auto b = static_cast<std::uint8_t>((*read)[0] & kByte);
	if (*room && b != 0) {
		m.state().storeAdds.push_back(b);
	}
	return std::uint16_t{*room};
}

// 135 and 143 (script-commands/100-199.md, Commands 135 and 143): two values and a variable. The low byte of the first
// goes in the list's first byte at 0 (for 143, the second's low byte at the same index of the paired list), and the
// variable gets 1; with none at 0 it gets 0 and nothing changes. 135's second value changes nothing.
Commands::Meaning listAdd(Command command, StoreList list) {
	return [command, list](Machine &m) -> Result<Flow> {
		constexpr std::uint16_t kByte = 0xFF;
		auto read = values<2>(m);
		auto out = read.and_then([&](auto) { return m.u16(); });
		if (!out) {
			return std::unexpected(out.error());
		}
		if (!m.input().storeListsFree) {
			return fail(std::format("{} asks for save section 12, and no save is given here", command));
		}
		// An entry with a first byte of 0 leaves the list's first 0 where it is.
		const auto added = std::ranges::count_if(m.state().listAdds, [list](const ListAdd &e) { return e.list == list && e.a != 0; });
		const bool room = (*m.input().storeListsFree)[static_cast<std::size_t>(list)] > added;
		const auto a = static_cast<std::uint8_t>((*read)[0] & kByte);
		const auto b = list == StoreList::Third ? static_cast<std::uint8_t>((*read)[1] & kByte) : std::uint8_t{0};
		if (room) {
			m.state().listAdds.push_back({list, a, b});
		}
		auto set = setVariable(m.state(), *out, room ? 1 : 0);
		return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
	};
}

// 676 (script-commands/600-699.md, Command 676): how many friend entries are in use.
Result<std::uint16_t> friendCountAnswer(Machine &m) {
	if (!m.input().friendCount) {
		return fail("676 asks for save section 29, and no save is given here");
	}
	return std::uint16_t{*m.input().friendCount};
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

// 535 (script-commands/500-599.md, Command 535): a variable, then a species (a value). One field draw r % 100 picks
// a bucket by kFindEdges; the species picks a row of the table; the variable gets that row's id. Goes on at once.
Result<Flow> onAccessoryFind(Machine &m) {
	constexpr std::uint16_t kFaces = 100;
	constexpr std::array<std::uint16_t, 9> kFindEdges{15, 30, 45, 60, 70, 80, 88, 93, 98};
	struct Group {
		std::uint16_t first, last;
		std::uint8_t row;
	};
	// Each listed species' row; any other's is kOtherRow.
	constexpr std::array<Group, 14> kGroups{{{387, 389, 2}, {390, 392, 0}, {393, 395, 1}, {25, 25, 4}, {35, 35, 4},
											 {417, 417, 4}, {440, 440, 4}, {54, 54, 3}, {425, 425, 3}, {427, 427, 3},
											 {39, 39, 5}, {255, 255, 5}, {285, 285, 5}, {300, 300, 5}}};
	constexpr std::uint8_t kOtherRow = 0;
	auto out = m.u16();
	auto species = out ? m.u16().and_then([&](std::uint16_t o) { return value(m.state(), o); })
					   : std::unexpected(out.error());
	if (!species) {
		return std::unexpected(species.error());
	}
	const std::span<const std::uint16_t> table = m.input().accessoryFinds;
	if (table.size() != kAccessoryGroups * kAccessoryBuckets) {
		return fail("535 without Amity Square's table");
	}
	auto drawn = fieldDraw(m, "535");
	if (!drawn) {
		return std::unexpected(drawn.error());
	}
	const auto edge = std::ranges::upper_bound(kFindEdges, static_cast<std::uint16_t>(*drawn % kFaces));
	const auto bucket = static_cast<std::size_t>(edge - kFindEdges.begin());
	const auto group = std::ranges::find_if(kGroups, [&](const Group &g) { return *species >= g.first && *species <= g.last; });
	const std::size_t row = group == kGroups.end() ? kOtherRow : group->row;
	if (auto set = setVariable(m.state(), *out, table[kAccessoryBuckets * row + bucket]); !set) {
		return std::unexpected(set.error());
	}
	return Flow::Continue;
}

void addSaveCommands(Commands &c) {
	c.set(Command::AccessoryFind, onAccessoryFind);
	c.set(Command::GiveAccessory, onGiveAccessory);
	c.set(Command::GiveBackdrop, onGiveBackdrop);
	c.set(Command::AccessoryRoom, onAccessoryRoom);
	c.set(Command::RandomAccessory, onRandomAccessory);
	c.set(Command::BackdropOwned, onBackdropOwned);
	c.set(Command::RecordRoom, onRecordRoom);
	c.set(Command::MarkSection12, onMarkSection12);
	c.set(Command::ResetSpecialSlot, onResetSpecialSlot);
	c.set(Command::ClearSlotWords, onClearSlotWords);
	c.set(Command::TodaysSwarm, onTodaysSwarm);
	c.set(Command::StartSwarms, onStartSwarms);
	c.set(Command::RecordUsed, onRecordUsed);
	c.set(Command::PhotoUsed, onPhotoUsed);
	c.set(Command::GiftWord, onGiftWord);
	c.set(Command::SavePeople, onSavePeople);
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
	c.set(Command::StoreAdd, given(Command::StoreAdd, storeAddAnswer));
	c.set(Command::FriendCount, given(Command::FriendCount, friendCountAnswer));
	c.set(Command::StoreListAdd, listAdd(Command::StoreListAdd, StoreList::Second));
	c.set(Command::StorePairAdd, listAdd(Command::StorePairAdd, StoreList::Third));
	c.set(Command::FreeBoxSlots, given(Command::FreeBoxSlots, freeBoxSlotsAnswer));
	c.set(Command::ExtraSaveMade, given(Command::ExtraSaveMade, extraSaveMadeAnswer));
	c.set(Command::HallSpeciesCount, given(Command::HallSpeciesCount, hallSpeciesAnswer));
	c.set(Command::FameEntries, onFameEntries);
	c.set(Command::TransferFull, given(Command::TransferFull, transferFullAnswer));
	c.set(Command::StartRoamer, onStartRoamer);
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
