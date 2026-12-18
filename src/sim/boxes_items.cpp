#include <format>
#include <string>
#include <utility>

#include "sim/boxes.h"

// Move items (docs/re/boxes.md, Move items): the item menu's rules on a Pokémon of the party or the boxes.
namespace pt::sim::boxes {

namespace {

rom::Error error(std::string text) { return rom::Error{"boxes: " + std::move(text)}; }

// Whether `item` given to `b` is refused.
bool orbRefused(const Battler &b, std::uint16_t item) { return item == kGriseousOrb && b.species != kGiratina; }

}  // namespace

Result<std::optional<Refusal>> moveItem(std::vector<Battler> &party, Boxes &boxes, Place place, ItemAsk ask,
										std::uint16_t &hand, const Data &data) {
	const Member *member = std::get_if<Member>(&place);
	const std::uint16_t *slot = std::get_if<std::uint16_t>(&place);
	if ((member && member->index >= party.size()) || (slot && (*slot >= kSlotCount || !filled(boxes.slots[*slot])))) {
		return std::unexpected(error("no Pokémon to move an item of"));
	}
	Battler b;
	if (member) {
		b = party[member->index];
	} else if (const Battler *in = std::get_if<Battler>(&boxes.slots[*slot])) {
		b = *in;
	} else {
		auto opened = data.open(std::get<Saved>(boxes.slots[*slot]));
		if (!opened) {
			return std::unexpected(opened.error());
		}
		b = *opened;
	}
	if (b.egg) {
		return Refusal::EggItem;
	}
	const bool holds = b.item != 0, holding = hand != 0;
	switch (ask) {
	case ItemAsk::Take:
		if (!holds) {
			return std::unexpected(error("TAKE from a Pokémon holding nothing"));
		}
		if (data.mail(b.item)) {
			return Refusal::HeldMail;
		}
		hand = std::exchange(b.item, 0);
		break;
	case ItemAsk::Give:
		if (!holding || holds) {
			return std::unexpected(error("GIVE with nothing in hand, or to a Pokémon holding one"));
		}
		if (orbRefused(b, hand)) {
			return Refusal::OrbNotGiratina;
		}
		b.item = std::exchange(hand, 0);
		break;
	case ItemAsk::Switch:
		if (!holding || !holds) {
			return std::unexpected(error("SWITCH with an item missing"));
		}
		if (data.mail(b.item)) {
			return Refusal::HeldMail;
		}
		if (orbRefused(b, hand)) {
			return Refusal::OrbNotGiratina;
		}
		std::swap(b.item, hand);
		break;
	case ItemAsk::Stow: {
		if (holding) {
			return stowHand(hand, data);
		}
		if (!holds) {
			return std::unexpected(error("BAG with no item"));
		}
		if (data.mail(b.item)) {
			return Refusal::HeldMail;
		}
		auto stowed = data.stow(b.item);
		if (!stowed) {
			return std::unexpected(stowed.error());
		}
		if (!*stowed) {
			return Refusal::BagFull;
		}
		b.item = 0;
		break;
	}
	}
	if (auto formed = data.formed ? data.formed(b) : Result<void>{}; !formed) {
		return std::unexpected(formed.error());
	}
	if (member) {
		party[member->index] = std::move(b);
	} else {
		boxes.slots[*slot] = std::move(b);
	}
	return std::nullopt;
}

Result<std::optional<Refusal>> stowHand(std::uint16_t &hand, const Data &data) {
	if (hand == 0) {
		return std::unexpected(error("nothing in hand to put away"));
	}
	if (data.mail(hand)) {
		return Refusal::HeldMail;
	}
	auto stowed = data.stow(hand);
	if (!stowed) {
		return std::unexpected(stowed.error());
	}
	if (!*stowed) {
		return Refusal::BagFull;
	}
	hand = 0;
	return std::nullopt;
}

}  // namespace pt::sim::boxes
