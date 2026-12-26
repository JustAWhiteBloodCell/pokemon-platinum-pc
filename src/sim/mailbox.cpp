#include "sim/mailbox.h"

#include <algorithm>
#include <format>

namespace pt::sim::mailbox {

namespace {

rom::Result<std::uint8_t> kindAt(const formats::Mailbox &box, std::size_t record) {
	if (record >= box.size() || !formats::holdsMail(box[record])) {
		return std::unexpected(rom::Error{std::format("the mailbox's record {} holds no mail", record)});
	}
	return box[record][formats::mailKindAt];
}

// The holder's letter from now on, one a Pokémon; the letters of Pokémon that left the party go.
void noteLetter(std::vector<formats::HeldMail> &letters, std::span<const battle::Battler> party, std::uint32_t personality,
				const formats::MailRecord &record) {
	std::erase_if(letters, [&](const formats::HeldMail &l) {
		return l.personality == personality || !std::ranges::contains(party, l.personality, &battle::Battler::personality);
	});
	letters.push_back(formats::HeldMail{personality, record});
}

}  // namespace

formats::MailRecord emptyRecord() { return formats::emptyMail(); }

formats::Mailbox emptyBox() {
	formats::Mailbox out;
	out.fill(emptyRecord());
	return out;
}

formats::Mailbox startBox(const formats::Mailbox &saved) {
	formats::Mailbox out = saved;
	std::ranges::replace(out, formats::MailRecord{}, emptyRecord());
	return out;
}

std::vector<std::uint8_t> filled(const formats::Mailbox &box) {
	std::vector<std::uint8_t> out;
	for (std::size_t n = 0; n < box.size(); ++n) {
		if (formats::holdsMail(box[n])) {
			out.push_back(static_cast<std::uint8_t>(n));
		}
	}
	return out;
}

rom::Result<bool> toBag(formats::Mailbox &box, std::size_t record, bag::Bag &bag, std::span<const std::uint8_t> pockets,
						std::uint8_t papers) {
	const auto kind = kindAt(box, record);
	if (!kind) {
		return std::unexpected(kind.error());
	}
	bool took = false;
	for (std::uint8_t n = 0; n < papers; ++n) {
		const auto room = bag::room(bag, pockets, paperOf(*kind), 1);
		if (!room) {
			return std::unexpected(rom::Error{"the mailbox: " + room.error().message});
		}
		if (*room) {
			if (auto added = bag::add(bag, pockets, paperOf(*kind), 1); !added) {
				return std::unexpected(rom::Error{"the mailbox: " + added.error().message});
			}
		}
		took = *room;
	}
	box[record] = emptyRecord();
	return took;
}

rom::Result<void> give(formats::Mailbox &box, std::size_t record, std::span<battle::Battler> party, std::size_t member,
					   std::vector<formats::HeldMail> &letters) {
	const auto kind = kindAt(box, record);
	if (!kind) {
		return std::unexpected(kind.error());
	}
	if (member >= party.size() || party[member].egg || party[member].item != 0) {
		return std::unexpected(rom::Error{std::format("the mailbox: party member {} cannot take a mail", member)});
	}
	noteLetter(letters, party, party[member].personality, box[record]);
	party[member].item = paperOf(*kind);
	box[record] = emptyRecord();
	return {};
}

void letterGone(std::vector<formats::HeldMail> &letters, std::span<const battle::Battler> party, std::size_t member) {
	if (member < party.size()) {
		noteLetter(letters, party, party[member].personality, emptyRecord());
	}
}

void hold(std::vector<formats::HeldMail> &letters, std::span<const battle::Battler> party, std::size_t member,
		  const formats::MailRecord &letter) {
	if (member < party.size()) {
		noteLetter(letters, party, party[member].personality, letter);
	}
}

std::optional<formats::MailRecord> letterOf(std::span<const formats::HeldMail> letters, const battle::Battler &holder) {
	const auto kind = kindOf(holder.item);
	if (!kind) {
		return std::nullopt;
	}
	const auto kept = std::ranges::find(letters, holder.personality, &formats::HeldMail::personality);
	if (kept != letters.end() && kept->record[formats::mailKindAt] == *kind) {
		return kept->record;
	}
	formats::MailRecord bare = emptyRecord();
	bare[formats::mailKindAt] = *kind;
	return bare;
}

rom::Result<bool> toBox(formats::Mailbox &box, std::span<battle::Battler> party, std::size_t member,
						std::vector<formats::HeldMail> &letters) {
	const auto letter = member < party.size() ? letterOf(letters, party[member]) : std::nullopt;
	if (!letter) {
		return std::unexpected(rom::Error{std::format("the mailbox: party member {} holds no letter", member)});
	}
	const auto free = std::ranges::find_if_not(box, formats::holdsMail);
	if (free == box.end()) {
		return false;
	}
	*free = *letter;
	party[member].item = 0;
	letterGone(letters, party, member);
	return true;
}

formats::MailRecord heldRecord(const formats::HeldMail &letter, std::uint16_t item) {
	const bool held = formats::holdsMail(letter.record) && item == paperOf(letter.record[formats::mailKindAt]);
	return held ? letter.record : emptyRecord();
}

std::vector<formats::HeldMail> startLetters(std::span<const formats::PartyMember> party) {
	std::vector<formats::HeldMail> out;
	for (const formats::PartyMember &m : party.first(std::min(party.size(), formats::kMostHeldMails))) {
		formats::HeldMail letter{.personality = m.personality};
		std::copy_n(m.battle.begin() + formats::kHeldMailAt, letter.record.size(), letter.record.begin());
		if (kindOf(m.item()) && formats::holdsMail(heldRecord(letter, m.item()))) {
			out.push_back(letter);
		}
	}
	return out;
}

}  // namespace pt::sim::mailbox
