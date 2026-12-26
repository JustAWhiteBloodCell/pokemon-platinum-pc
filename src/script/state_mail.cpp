// The PC's mailbox and the letters given from it in the saved script state (docs/design/mail.md).

#include "script/state_parts.h"

namespace pt::script::state_parts {

namespace {

constexpr std::uint8_t kNoKind = 0xFF;  // an empty record's

void putRecord(std::vector<std::uint8_t> &out, const formats::MailRecord &record) {
	out.insert(out.end(), record.begin(), record.end());
}

formats::MailRecord recordFrom(Reader &r) {
	formats::MailRecord out{};
	for (std::uint8_t &byte : out) {
		byte = static_cast<std::uint8_t>(r.get(1));
	}
	return out;
}

}  // namespace

void saveMail(std::vector<std::uint8_t> &out, const ScriptState &s) {
	put(out, s.mailbox ? 1 : 0, 1);
	if (s.mailbox) {
		for (const formats::MailRecord &record : *s.mailbox) {
			putRecord(out, record);
		}
	}
	put(out, s.letters.size(), 1);
	for (const formats::HeldMail &letter : s.letters) {
		put(out, letter.personality, 4);
		putRecord(out, letter.record);
	}
}

Result<void> loadMail(Reader &r, ScriptState &s) {
	const auto kept = r.get(1);
	if (kept > 1) {
		return fail("the script state has a bad mark for the mailbox");
	}
	if (kept == 1) {
		formats::Mailbox box;
		for (formats::MailRecord &record : box) {
			record = recordFrom(r);
		}
		s.mailbox = box;
	}
	const auto letters = r.get(1);
	if (letters > formats::kMostHeldMails) {
		return fail("the script state has more letters than Pokémon to hold them");
	}
	for (std::uint64_t n = 0; n < letters && !r.past; ++n) {
		const auto personality = static_cast<std::uint32_t>(r.get(4));
		s.letters.push_back(formats::HeldMail{personality, recordFrom(r)});
		if (const auto kind = s.letters.back().record[formats::mailKindAt];
			!r.past && kind != kNoKind && kind >= formats::mailKinds) {
			return fail("the script state has a held letter of an unknown kind");
		}
	}
	return {};
}

}  // namespace pt::script::state_parts
