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

formats::MailRecord emptyRecord() {
	// The writer's language and game stay (saves.md, The mailbox); the name, the icons and the words are the end mark.
	constexpr std::uint8_t kLanguage = 2, kGame = 12, kNone = 0xFF;
	constexpr std::size_t kLanguageAt = 5, kGameAt = 6, kNameAt = 8, kFormsAt = 0x1E, kPhrasesAt = 0x20;
	constexpr std::size_t kPhraseBytes = 8, kSentenceAt = 2;
	formats::MailRecord out{};
	std::fill(out.begin() + kNameAt, out.end(), kNone);
	out[kLanguageAt] = kLanguage;
	out[kGameAt] = kGame;
	out[formats::mailKindAt] = kNone;
	out[kFormsAt] = out[kFormsAt + 1] = 0;
	for (std::size_t at = kPhrasesAt; at < out.size(); at += kPhraseBytes) {
		out[at + kSentenceAt] = out[at + kSentenceAt + 1] = 0;
	}
	return out;
}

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

rom::Result<bool> toBag(formats::Mailbox &box, std::size_t record, bag::Bag &bag, std::span<const std::uint8_t> pockets) {
	const auto kind = kindAt(box, record);
	if (!kind) {
		return std::unexpected(kind.error());
	}
	const auto room = bag::room(bag, pockets, paperOf(*kind), 1);
	if (!room) {
		return std::unexpected(rom::Error{"the mailbox: " + room.error().message});
	}
	if (*room) {
		if (auto added = bag::add(bag, pockets, paperOf(*kind), 1); !added) {
			return std::unexpected(rom::Error{"the mailbox: " + added.error().message});
		}
	}
	box[record] = emptyRecord();
	return *room;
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

formats::MailRecord heldRecord(const formats::HeldMail &letter, std::uint16_t item) {
	const bool held = formats::holdsMail(letter.record) && item == paperOf(letter.record[formats::mailKindAt]);
	return held ? letter.record : emptyRecord();
}

}  // namespace pt::sim::mailbox
