#include "sim/boxes.h"

#include <algorithm>
#include <format>
#include <string>
#include <utility>

namespace pt::sim::boxes {

namespace {

rom::Error error(std::string text) { return rom::Error{"boxes: " + std::move(text)}; }

// The Pokémon in a filled slot, opened from the save when it is the save's.
Result<Battler> pokemonIn(const Slot &slot, const Data &data) {
	if (const Battler *b = std::get_if<Battler>(&slot)) {
		return *b;
	}
	if (const Saved *s = std::get_if<Saved>(&slot)) {
		return data.open(*s);
	}
	return std::unexpected(error("the slot is empty"));
}

bool knows(const Battler &b, std::uint16_t move) { return std::ranges::find(b.moves, move) != b.moves.end(); }

// Whether a Pokémon other than the one at `place` knows `move`, in the party or a box.
Result<bool> otherKnows(std::span<const Battler> party, const Boxes &boxes, Place place, std::uint16_t move,
						const Data &data) {
	const Member *member = std::get_if<Member>(&place);
	for (std::size_t i = 0; i < party.size(); ++i) {
		if ((!member || member->index != i) && knows(party[i], move)) {
			return true;
		}
	}
	const std::uint16_t *at = std::get_if<std::uint16_t>(&place);
	for (std::size_t i = 0; i < kSlotCount; ++i) {
		if (!filled(boxes.slots[i]) || (at && *at == i)) {
			continue;
		}
		auto b = pokemonIn(boxes.slots[i], data);
		if (!b) {
			return std::unexpected(b.error());
		}
		if (knows(*b, move)) {
			return true;
		}
	}
	return false;
}

}  // namespace

std::optional<std::uint16_t> firstEmpty(const Boxes &boxes, std::uint8_t box) {
	for (std::size_t i = 0; box < kBoxCount && i < kBoxSlots; ++i) {
		const std::size_t at = box * kBoxSlots + i;
		if (!filled(boxes.slots[at])) {
			return static_cast<std::uint16_t>(at);
		}
	}
	return std::nullopt;
}

std::optional<std::uint16_t> firstEmptyFrom(const Boxes &boxes) {
	for (std::size_t i = 0; i < kBoxCount; ++i) {
		if (auto at = firstEmpty(boxes, static_cast<std::uint8_t>((boxes.current + i) % kBoxCount))) {
			return at;
		}
	}
	return std::nullopt;
}

bool lastAble(std::span<const Battler> party, std::size_t member) {
	const auto count = std::ranges::count_if(party, [](const Battler &b) { return battle::able(b); });
	return count < 2 && member < party.size() && battle::able(party[member]);
}

Result<std::optional<Refusal>> deposit(std::vector<Battler> &party, Boxes &boxes, std::size_t member,
									   std::uint8_t box, const Data &data) {
	if (member >= party.size() || box >= kBoxCount) {
		return std::unexpected(error(std::format("party member {} into box {}", member, box)));
	}
	if (lastAble(party, member)) {
		return Refusal::LastAble;
	}
	if (data.mail(party[member].item)) {
		return Refusal::Mail;
	}
	const auto at = firstEmpty(boxes, box);
	if (!at) {
		return Refusal::BoxFull;
	}
	auto boxed = data.box(party[member]);
	if (!boxed) {
		return std::unexpected(boxed.error());
	}
	boxes.slots[*at] = *boxed;
	party.erase(party.begin() + static_cast<std::ptrdiff_t>(member));
	return std::nullopt;
}

Result<std::optional<Refusal>> withdraw(std::vector<Battler> &party, Boxes &boxes, std::uint16_t slot,
										const Data &data) {
	if (slot >= kSlotCount || !filled(boxes.slots[slot])) {
		return std::unexpected(error(std::format("slot {} holds no Pokémon to withdraw", slot)));
	}
	if (party.size() >= kPartyLimit) {
		return Refusal::PartyFull;
	}
	auto b = pokemonIn(boxes.slots[slot], data);
	if (!b) {
		return std::unexpected(b.error());
	}
	party.push_back(*b);
	boxes.slots[slot] = std::monostate{};
	return std::nullopt;
}

Result<void> show(Boxes &boxes, std::uint8_t box) {
	if (box >= kBoxCount) {
		return std::unexpected(error(std::format("box {} is past the last", box)));
	}
	boxes.current = box;
	return {};
}

Result<void> move(Boxes &boxes, std::uint16_t from, std::uint16_t to) {
	if (from >= kSlotCount || to >= kSlotCount) {
		return std::unexpected(error(std::format("slot {} to slot {}", from, to)));
	}
	std::swap(boxes.slots[from], boxes.slots[to]);
	return {};
}

Result<std::optional<Refusal>> release(std::vector<Battler> &party, Boxes &boxes, Place place, const Data &data) {
	const Member *member = std::get_if<Member>(&place);
	const std::uint16_t *slot = std::get_if<std::uint16_t>(&place);
	if ((member && member->index >= party.size()) || (slot && (*slot >= kSlotCount || !filled(boxes.slots[*slot])))) {
		return std::unexpected(error("no Pokémon there to release"));
	}
	auto b = member ? Result<Battler>(party[member->index]) : pokemonIn(boxes.slots[*slot], data);
	if (!b) {
		return std::unexpected(b.error());
	}
	if (b->egg) {
		return Refusal::Egg;
	}
	if (data.mail(b->item)) {
		return Refusal::Mail;
	}
	if (member && lastAble(party, member->index)) {
		return Refusal::LastAble;
	}
	for (std::uint16_t kept : kKeptMoves) {
		if (!knows(*b, kept)) {
			continue;
		}
		auto other = otherKnows(party, boxes, place, kept, data);
		if (!other) {
			return std::unexpected(other.error());
		}
		if (!*other) {
			return Refusal::OnlyMove;
		}
	}
	if (member) {
		party.erase(party.begin() + static_cast<std::ptrdiff_t>(member->index));
	} else {
		boxes.slots[*slot] = std::monostate{};
	}
	return std::nullopt;
}

namespace {

// Party member `member` leaving for slot `slot`, `in` coming back in its place if the slot held one.
Result<std::optional<Refusal>> swapOut(std::vector<Battler> &party, Boxes &boxes, std::size_t member,
									   std::uint16_t slot, const Data &data) {
	std::optional<Battler> in;
	if (filled(boxes.slots[slot])) {
		auto b = pokemonIn(boxes.slots[slot], data);
		if (!b) {
			return std::unexpected(b.error());
		}
		in = *b;
	}
	if (data.mail(party[member].item)) {
		return Refusal::Mail;
	}
	if (lastAble(party, member) && !(in && battle::able(*in))) {
		return Refusal::LastAble;
	}
	auto boxed = data.box(party[member]);
	if (!boxed) {
		return std::unexpected(boxed.error());
	}
	boxes.slots[slot] = *boxed;
	if (in) {
		party[member] = *in;
	} else {
		party.erase(party.begin() + static_cast<std::ptrdiff_t>(member));
	}
	return std::nullopt;
}

}  // namespace

Result<std::optional<Refusal>> place(std::vector<Battler> &party, Boxes &boxes, Place from, Place to,
									 const Data &data) {
	const Member *fromMember = std::get_if<Member>(&from), *toMember = std::get_if<Member>(&to);
	const std::uint16_t *fromSlot = std::get_if<std::uint16_t>(&from), *toSlot = std::get_if<std::uint16_t>(&to);
	if ((fromMember && fromMember->index >= party.size()) ||
		(fromSlot && (*fromSlot >= kSlotCount || !filled(boxes.slots[*fromSlot]))) ||
		(toMember && toMember->index > party.size()) || (toSlot && *toSlot >= kSlotCount)) {
		return std::unexpected(error("no Pokémon to move, or no place to put it"));
	}
	if (fromSlot && toSlot) {
		std::swap(boxes.slots[*fromSlot], boxes.slots[*toSlot]);
		return std::nullopt;
	}
	if (fromMember && toSlot) {
		return swapOut(party, boxes, fromMember->index, *toSlot, data);
	}
	if (fromSlot && toMember->index < party.size()) {
		return swapOut(party, boxes, toMember->index, *fromSlot, data);
	}
	if (fromSlot) {
		if (party.size() >= kPartyLimit) {
			return Refusal::PartyFull;
		}
		auto b = pokemonIn(boxes.slots[*fromSlot], data);
		if (!b) {
			return std::unexpected(b.error());
		}
		party.push_back(*b);
		boxes.slots[*fromSlot] = std::monostate{};
		return std::nullopt;
	}
	// Within the party: a swap, or to its end.
	const auto m = static_cast<std::ptrdiff_t>(fromMember->index);
	if (toMember->index < party.size()) {
		std::swap(party[fromMember->index], party[toMember->index]);
	} else {
		std::rotate(party.begin() + m, party.begin() + m + 1, party.end());
	}
	return std::nullopt;
}

}  // namespace pt::sim::boxes
