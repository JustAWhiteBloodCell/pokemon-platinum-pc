// The party reads of the move tutors, the move deleter, Route 222's size record and the places that look for a kind of
// member, commands 449-452, 454-459, 531 and 584: what the engine does for each (docs/design/script-runner.md). What each command does, with its evidence, is in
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

// The moves of party member `slot`, with the forgetting 457 asked this far (state.h, movesForgotten); an egg's are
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
	for (const MoveForgot &f : m.state().movesForgotten) {
		if (f.slot == slot) {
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
// move; whoever keeps the party moves the later ones up with their PP (state.h, movesForgotten).
Result<Flow> onForgetMove(Machine &m) {
	auto read = slotAndMoveSlot(m, 457);
	auto known = read.and_then([&](const std::array<std::uint16_t, 2> &r) { return movesOf(m, r[0], 457); });
	if (!known) {
		return std::unexpected(known.error());
	}
	m.state().movesForgotten.push_back(
		MoveForgot{static_cast<std::uint8_t>((*read)[0]), static_cast<std::uint8_t>((*read)[1])});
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

}  // namespace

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
}

}  // namespace pt::script
