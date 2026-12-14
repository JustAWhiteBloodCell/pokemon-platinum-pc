// The party reads of the move tutors, the move deleter, Route 222's size record and the places that look for a kind of
// member, commands 449-452, 454-459, 531, 584, 741 and 743-747: what the engine does for each (docs/design/script-runner.md). What each command does, with its evidence, is in
// docs/re/game-scripts.md.

#include <algorithm>
#include <format>

#include "script/command_parts.h"
#include "script/sizes.h"

namespace pt::script {

namespace {

// What 531 gives when no member has the nature (script-commands/500-599.md, Commands 531 and 584).
constexpr std::uint16_t kNoNatureFound = 0xFF;

// 531 (script-commands/500-599.md, Commands 531 and 584): a variable, then a nature (a value); the variable gets the
// first party slot, eggs passed over, whose nature is that one, else kNoNatureFound.
Result<Flow> onFindNature(Machine &m) {
	auto out = m.u16();
	auto nature = out.and_then([&](std::uint16_t) { return values<1>(m); });
	if (!nature) {
		return std::unexpected(nature.error());
	}
	const auto &natures = m.input().partyNatures;
	const auto &species = m.input().partySpecies;
	if (!natures || !species || natures->size() != species->size()) {
		return fail("531 asks for the party, and no party is given here");
	}
	std::uint16_t found = kNoNatureFound;
	for (std::size_t slot = 0; slot < natures->size(); ++slot) {
		if ((*species)[slot] != 0 && (*natures)[slot] == (*nature)[0]) {
			found = static_cast<std::uint16_t>(slot);
			break;
		}
	}
	auto set = setVariable(m.state(), *out, found);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 584 (script-commands/500-599.md, Commands 531 and 584): two variables, then a party slot (a value); the variables get
// the member's first and second types.
Result<Flow> onMemberTypes(Machine &m) {
	auto first = m.u16();
	auto second = first.and_then([&](std::uint16_t) { return m.u16(); });
	auto slot = second.and_then([&](std::uint16_t) { return values<1>(m); });
	if (!slot) {
		return std::unexpected(slot.error());
	}
	const auto &types = m.input().partyTypes;
	if (!types) {
		return fail("584 asks for the party, and no party is given here");
	}
	if ((*slot)[0] >= types->size()) {
		return fail(std::format("584 asks for party slot {}, past the {} in the party", (*slot)[0], types->size()));
	}
	const std::array<std::uint8_t, 2> &pair = (*types)[(*slot)[0]];
	if (pair[0] == kTypesNotRead) {
		return fail(std::format("584 asks for the types of party slot {}, an Arceus whose plate is not read (O225)",
								(*slot)[0]));
	}
	auto set = setVariable(m.state(), *first, pair[0]).and_then([&] { return setVariable(m.state(), *second, pair[1]); });
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// The moves of party member `slot`, with the forgetting 457 asked this far (state.h, moveChanges); an egg's are
// none. A failure names `command` where no party is given or the slot is past it.
Result<std::array<std::uint16_t, kMoveSlots>> movesOf(Machine &m, std::uint16_t slot, std::uint16_t command) {
	const auto &moves = m.input().partyMoves;
	const auto &species = m.input().partySpecies;
	if (!moves || !species || moves->size() != species->size()) {
		return fail(std::format("{} asks for the party, and no party is given here", command));
	}
	if (slot >= moves->size()) {
		return fail(std::format("{} asks for party slot {}, past the {} in the party", command, slot, moves->size()));
	}
	std::array<std::uint16_t, kMoveSlots> known = (*species)[slot] != 0 ? (*moves)[slot] : std::array<std::uint16_t, kMoveSlots>{};
	for (const MoveChange &f : m.state().moveChanges) {
		if (f.slot == slot && f.move != kForgetMove) {
			known[f.moveSlot] = f.move;
		} else if (f.slot == slot) {
			std::shift_left(known.begin() + f.moveSlot, known.end(), 1);
			known.back() = 0;
		}
	}
	return known;
}

// A party slot and a move slot (values), the move slot below kMoveSlots.
Result<std::array<std::uint16_t, 2>> slotAndMoveSlot(Machine &m, std::uint16_t command) {
	auto read = values<2>(m);
	if (read && (*read)[1] >= kMoveSlots) {
		return fail(std::format("{}: move slot {} is past the {} a member has", command, (*read)[1], kMoveSlots));
	}
	return read;
}

// 454 (script-commands/400-499.md, Commands 454-459): a party slot (a value). The game opens the member's summary to
// pick a move and waits; play has none yet (O226) and goes on at once, as if backed out of, so 455 gives kNoMovePicked.
Result<Flow> onPickMoveToForget(Machine &m) {
	auto slot = values<1>(m);
	return slot ? Result<Flow>(Flow::Continue) : std::unexpected(slot.error());
}

// 455 (script-commands/400-499.md, Commands 454-459): a variable, which gets the move slot 454's summary picked, or
// kNoMovePicked when it was backed out of, as play's always is.
Result<Flow> onMovePickedToForget(Machine &m) {
	constexpr std::uint16_t kNoMovePicked = 0xFF;
	auto out = m.u16();
	auto set = out.and_then([&](std::uint16_t var) { return setVariable(m.state(), var, kNoMovePicked); });
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 456 (script-commands/400-499.md, Commands 454-459): a variable, then a party slot (a value); the variable gets how
// many moves the member knows, 0 for an egg.
Result<Flow> onKnownMoveCount(Machine &m) {
	auto out = m.u16();
	auto slot = out.and_then([&](std::uint16_t) { return values<1>(m); });
	auto known = slot.and_then([&](const std::array<std::uint16_t, 1> &s) { return movesOf(m, s[0], 456); });
	if (!known) {
		return std::unexpected(known.error());
	}
	auto set = setVariable(m.state(), *out, static_cast<std::uint16_t>(kMoveSlots - std::ranges::count(*known, 0)));
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 457 (script-commands/400-499.md, Commands 454-459): a party slot and a move slot (values). The member forgets that
// move; whoever keeps the party moves the later ones up with their PP (state.h, moveChanges).
Result<Flow> onForgetMove(Machine &m) {
	auto read = slotAndMoveSlot(m, 457);
	auto known = read.and_then([&](const std::array<std::uint16_t, 2> &r) { return movesOf(m, r[0], 457); });
	if (!known) {
		return std::unexpected(known.error());
	}
	m.state().moveChanges.push_back(
		MoveChange{static_cast<std::uint8_t>((*read)[0]), static_cast<std::uint8_t>((*read)[1])});
	return Flow::Continue;
}

// 458 (script-commands/400-499.md, Commands 454-459): a variable, a party slot and a move slot (values); the variable
// gets the move in that slot, 0 for none.
Result<Flow> onMoveAt(Machine &m) {
	auto out = m.u16();
	auto read = out.and_then([&](std::uint16_t) { return slotAndMoveSlot(m, 458); });
	auto known = read.and_then([&](const std::array<std::uint16_t, 2> &r) { return movesOf(m, r[0], 458); });
	if (!known) {
		return std::unexpected(known.error());
	}
	auto set = setVariable(m.state(), *out, (*known)[(*read)[1]]);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 459 (script-commands/400-499.md, Commands 454-459): a buffer (a byte), a party slot and a move slot (values); the
// buffer gets that move's name.
Result<Flow> onBufferMemberMove(Machine &m) {
	auto n = m.u8();
	auto read = n.and_then([&](std::uint8_t) { return slotAndMoveSlot(m, 459); });
	auto known = read.and_then([&](const std::array<std::uint16_t, 2> &r) { return movesOf(m, r[0], 459); });
	if (!known) {
		return std::unexpected(known.error());
	}
	if (*n >= bufferCount) {
		return fail(std::format("message buffer {} is past the {} kept", *n, bufferCount));
	}
	m.state().buffers[*n] = Text::MoveName;
	m.state().bufferValues[*n] = (*known)[(*read)[1]];
	return Flow::Continue;
}

// The size key and species of party member `slot`, or a failure naming `command`.
Result<std::pair<std::uint16_t, std::uint16_t>> sizedMember(Machine &m, std::uint16_t slot, std::uint16_t command) {
	const auto &keys = m.input().partySizeKeys;
	const auto &species = m.input().partySpecies;
	if (!keys || !species || keys->size() != species->size()) {
		return fail(std::format("{} asks for the party, and no party is given here", command));
	}
	if (slot >= keys->size()) {
		return fail(std::format("{} asks for party slot {}, past the {} in the party", command, slot, keys->size()));
	}
	return std::pair{(*keys)[slot], (*species)[slot]};
}

// A species' height in decimetres, or a failure naming `command`.
Result<std::uint32_t> heightOf(Machine &m, std::uint16_t species, std::uint16_t command) {
	const auto heights = m.input().speciesHeights;
	if (species >= heights.size()) {
		return fail(std::format("{} asks for the height of species {}, which none is given for", command, species));
	}
	return heights[species];
}

// The record's size key (kSizeRecordVariable).
Result<std::uint16_t> sizeRecord(Machine &m) { return value(m.state(), kSizeRecordVariable); }

// 449 (script-commands/400-499.md, Commands 449-452): a variable, then a party slot (a value). The member's length and
// the record's, both with the member's species' height, in tenths of an inch: the variable gets kSizeEqual,
// kSizeLarger or kSizeSmaller. The game also hands a larger member to a TV record of section 27, which play does not
// keep (O227).
Result<Flow> onCompareSize(Machine &m) {
	constexpr std::uint16_t kSizeSmaller = 0, kSizeEqual = 1, kSizeLarger = 2;
	auto out = m.u16();
	auto slot = out.and_then([&](std::uint16_t) { return values<1>(m); });
	auto sized = slot.and_then([&](const std::array<std::uint16_t, 1> &s) { return sizedMember(m, s[0], 449); });
	auto height = sized.and_then([&](const auto &p) { return heightOf(m, p.second, 449); });
	auto record = height.and_then([&](std::uint32_t) { return sizeRecord(m); });
	if (!record) {
		return std::unexpected(record.error());
	}
	const std::int64_t mine = sizeTenths(sized->first, *height), best = sizeTenths(*record, *height);
	auto set = setVariable(m.state(), *out, mine == best ? kSizeEqual : mine > best ? kSizeLarger : kSizeSmaller);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 450 (script-commands/400-499.md, Commands 449-452): a party slot (a value), whose size key becomes the record.
Result<Flow> onRecordSize(Machine &m) {
	auto slot = values<1>(m);
	auto sized = slot.and_then([&](const std::array<std::uint16_t, 1> &s) { return sizedMember(m, s[0], 450); });
	auto set = sized.and_then([&](const auto &p) { return setVariable(m.state(), kSizeRecordVariable, p.first); });
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 451 and 452's buffers: a length in tenths of an inch, its inches in buffer `whole` with at most kWholeDigits digits
// and its tenth in `tenth`, neither padded.
Result<Flow> bufferLength(Machine &m, std::uint8_t whole, std::uint8_t tenth, std::int64_t tenths) {
	constexpr std::uint8_t kWholeDigits = 3, kTenthDigits = 1;
	if (whole >= bufferCount || tenth >= bufferCount) {
		return fail(std::format("message buffers {} and {}: past the {} kept", whole, tenth, bufferCount));
	}
	const auto put = [&](std::uint8_t n, std::int64_t v, std::uint8_t digits) {
		m.state().buffers[n] = Text::PaddedNumber;
		m.state().bufferNumbers[n] = BufferNumber{static_cast<std::uint32_t>(v), digits, NumberPad::None};
	};
	put(whole, tenths / 10, kWholeDigits);
	put(tenth, tenths % 10, kTenthDigits);
	return Flow::Continue;
}

// 451 (script-commands/400-499.md, Commands 449-452): two buffers (bytes) and a party slot (a value); they get the
// member's length (bufferLength).
Result<Flow> onBufferMemberSize(Machine &m) {
	auto whole = m.u8();
	auto tenth = whole.and_then([&](std::uint8_t) { return m.u8(); });
	auto slot = tenth.and_then([&](std::uint8_t) { return values<1>(m); });
	auto sized = slot.and_then([&](const std::array<std::uint16_t, 1> &s) { return sizedMember(m, s[0], 451); });
	auto height = sized.and_then([&](const auto &p) { return heightOf(m, p.second, 451); });
	if (!height) {
		return std::unexpected(height.error());
	}
	return bufferLength(m, *whole, *tenth, sizeTenths(sized->first, *height));
}

// 452 (script-commands/400-499.md, Commands 449-452): two buffers (bytes) and a species (a value); they get the
// record's length with that species' height (bufferLength).
Result<Flow> onBufferRecordSize(Machine &m) {
	auto whole = m.u8();
	auto tenth = whole.and_then([&](std::uint8_t) { return m.u8(); });
	auto species = tenth.and_then([&](std::uint8_t) { return values<1>(m); });
	auto height = species.and_then([&](const std::array<std::uint16_t, 1> &s) { return heightOf(m, s[0], 452); });
	auto record = height.and_then([&](std::uint32_t) { return sizeRecord(m); });
	if (!record) {
		return std::unexpected(record.error());
	}
	return bufferLength(m, *whole, *tenth, sizeTenths(*record, *height));
}

// The tutor's row for `move`, or a failure naming `command`.
Result<TutorMove> tutorRow(Machine &m, std::uint16_t move, std::uint16_t command) {
	const std::span<const TutorMove> table = m.input().tutorMoves;
	if (table.size() != kTutorRows) {
		return fail(std::format("{} needs the move tutor's table from overlay 5", command));
	}
	const auto found = std::ranges::find(table, move, &TutorMove::move);
	if (found == table.end()) {
		return fail(std::format("{}: move {} is not in the move tutor's table", command, move));
	}
	return *found;
}

// 741 (script-commands/700-799.md, Commands 741 and 743-747): a party slot and a group (values), then a variable, which
// gets 1 when the member can learn a move of that group it does not know (tutorMovesFor), else 0.
Result<Flow> onCanLearnFromTutor(Machine &m) {
	auto asked = values<2>(m);
	auto out = asked.and_then([&](const std::array<std::uint16_t, 2> &) { return m.u16(); });
	auto offered = out.and_then([&](std::uint16_t) { return tutorMovesFor(m, (*asked)[0], (*asked)[1], 741); });
	if (!offered) {
		return std::unexpected(offered.error());
	}
	auto set = setVariable(m.state(), *out, offered->empty() ? 0 : 1);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 743 (script-commands/700-799.md, Commands 741 and 743-747): a party slot and a move (values). The game opens the
// member's summary to pick a move to forget for the new one and waits; play has none yet (O226) and goes on at once,
// as if backed out of, so 744 gives kSummaryBack.
Result<Flow> onPickMoveToReplace(Machine &m) {
	auto asked = values<2>(m);
	return asked ? Result<Flow>(Flow::Continue) : std::unexpected(asked.error());
}

// 744 (script-commands/700-799.md, Commands 741 and 743-747): a variable, which gets the move slot 743's summary
// picked, or kSummaryBack when it was backed out of, as play's always is.
Result<Flow> onMovePickedToReplace(Machine &m) {
	constexpr std::uint16_t kSummaryBack = 4;
	auto out = m.u16();
	auto set = out.and_then([&](std::uint16_t var) { return setVariable(m.state(), var, kSummaryBack); });
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 745 (script-commands/700-799.md, Commands 741 and 743-747): a party slot, a move slot and a move (values). The move
// goes into that slot with its base PP; whoever keeps the party writes it (state.h, moveChanges).
Result<Flow> onTeachTutorMove(Machine &m) {
	auto read = slotAndMoveSlot(m, 745);
	auto move = read.and_then([&](const std::array<std::uint16_t, 2> &) { return values<1>(m); });
	auto known = move.and_then([&](const std::array<std::uint16_t, 1> &) { return movesOf(m, (*read)[0], 745); });
	if (!known) {
		return std::unexpected(known.error());
	}
	if ((*move)[0] == 0 || (*move)[0] == kForgetMove) {
		return fail(std::format("745: move {:#x}", (*move)[0]));
	}
	m.state().moveChanges.push_back(
		MoveChange{static_cast<std::uint8_t>((*read)[0]), static_cast<std::uint8_t>((*read)[1]), (*move)[0]});
	return Flow::Continue;
}

// The shards a tutor row costs, item kFirstShard + n for cost n (script-commands/700-799.md, Commands 741 and 743-747).
constexpr std::uint16_t kFirstShard = 72;

// 746 (script-commands/700-799.md, Commands 741 and 743-747): a move (a value), then a variable, which gets 1 when the
// bag holds each shard the move costs, else 0. A move not in the table is refused (the game asserts).
Result<Flow> onAffordTutorMove(Machine &m) {
	auto move = values<1>(m);
	auto out = move.and_then([&](const std::array<std::uint16_t, 1> &) { return m.u16(); });
	auto row = out.and_then([&](std::uint16_t) { return tutorRow(m, (*move)[0], 746); });
	if (!row) {
		return std::unexpected(row.error());
	}
	if (!m.input().itemCount) {
		return fail("746 asks for the bag, and no bag is given here");
	}
	bool afford = true;
	for (std::size_t n = 0; n < row->costs.size(); ++n) {
		if (row->costs[n] == 0) {
			continue;
		}
		auto held = m.input().itemCount(static_cast<std::uint16_t>(kFirstShard + n), m.state().items);
		if (!held) {
			return fail(std::format("746: {}", held.error().message));
		}
		afford = afford && *held && **held >= row->costs[n];
	}
	auto set = setVariable(m.state(), *out, afford ? 1 : 0);
	return set ? Result<Flow>(Flow::Continue) : std::unexpected(set.error());
}

// 747 (script-commands/700-799.md, Commands 741 and 743-747): a move (a value); the shards it costs leave the bag.
Result<Flow> onPayTutorMove(Machine &m) {
	auto move = values<1>(m);
	auto row = move.and_then([&](const std::array<std::uint16_t, 1> &mv) { return tutorRow(m, mv[0], 747); });
	if (!row) {
		return std::unexpected(row.error());
	}
	for (std::size_t n = 0; n < row->costs.size(); ++n) {
		if (row->costs[n] != 0) {
			m.state().items.push_back({static_cast<std::uint16_t>(kFirstShard + n), row->costs[n], true});
		}
	}
	return Flow::Continue;
}

}  // namespace

Result<std::vector<std::uint16_t>> tutorMovesFor(Machine &m, std::uint16_t slot, std::uint16_t group,
												 std::uint16_t command) {
	const std::span<const TutorMove> table = m.input().tutorMoves;
	const auto &bits = m.input().partyTutorBits;
	if (table.size() != kTutorRows) {
		return fail(std::format("{} needs the move tutor's table from overlay 5", command));
	}
	if (!bits || slot >= bits->size()) {
		return fail(std::format("{} asks for party slot {}, and the party gives no tutor row for it", command, slot));
	}
	auto known = movesOf(m, slot, command);
	if (!known) {
		return std::unexpected(known.error());
	}
	constexpr std::size_t kRowsPerByte = 8;
	std::vector<std::uint16_t> out;
	for (std::size_t i = 0; i < table.size(); ++i) {
		const bool allowed = ((*bits)[slot][i / kRowsPerByte] >> (i % kRowsPerByte) & 1) != 0;
		if (allowed && table[i].group == group && !std::ranges::contains(*known, table[i].move)) {
			out.push_back(table[i].move);
		}
	}
	return out;
}

void addTutorCommands(Commands &c) {
	c.set(Command::FindNature, onFindNature);
	c.set(Command::MemberTypes, onMemberTypes);
	c.set(Command::CompareSize, onCompareSize);
	c.set(Command::RecordSize, onRecordSize);
	c.set(Command::BufferMemberSize, onBufferMemberSize);
	c.set(Command::BufferRecordSize, onBufferRecordSize);
	c.set(Command::PickMoveToForget, onPickMoveToForget);
	c.set(Command::MovePickedToForget, onMovePickedToForget);
	c.set(Command::KnownMoveCount, onKnownMoveCount);
	c.set(Command::ForgetMove, onForgetMove);
	c.set(Command::MoveAt, onMoveAt);
	c.set(Command::BufferMemberMove, onBufferMemberMove);
	c.set(Command::CanLearnFromTutor, onCanLearnFromTutor);
	c.set(Command::PickMoveToReplace, onPickMoveToReplace);
	c.set(Command::MovePickedToReplace, onMovePickedToReplace);
	c.set(Command::TeachTutorMove, onTeachTutorMove);
	c.set(Command::AffordTutorMove, onAffordTutorMove);
	c.set(Command::PayTutorMove, onPayTutorMove);
}

}  // namespace pt::script
