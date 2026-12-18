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

}  // namespace pt::sim::boxes
