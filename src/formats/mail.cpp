#include "formats/mail.h"

#include <algorithm>

namespace pt::formats {

namespace {

// docs/design/mail.md, A letter's bytes.
constexpr std::size_t kGenderAt = 4, kLanguageAt = 5, kGameAt = 6, kNameAt = 8, kNameLetters = 8, kIconsAt = 0x18,
					  kFormsAt = 0x1E, kPhrasesAt = 0x20;
constexpr std::size_t kPhraseBytes = 8, kSentenceAt = 2, kWordsAt = 4;
constexpr std::uint16_t kEnd = 0xFFFF, kNumberMask = 0x0FFF;
constexpr unsigned kRowShift = 12, kFormBits = 5, kFormMask = (1U << kFormBits) - 1;

}  // namespace

MailRecord emptyMail() {
	// The writer's language and game stay (saves.md, The mailbox); the name, the icons and the words are the end mark.
	constexpr std::uint8_t kLanguage = 2, kGame = 12, kNone = 0xFF;
	MailRecord out{};
	std::fill(out.begin() + kNameAt, out.end(), kNone);
	out[kLanguageAt] = kLanguage;
	out[kGameAt] = kGame;
	out[mailKindAt] = kNone;
	out[kFormsAt] = out[kFormsAt + 1] = 0;
	for (std::size_t at = kPhrasesAt; at < out.size(); at += kPhraseBytes) {
		out[at + kSentenceAt] = out[at + kSentenceAt + 1] = 0;
	}
	return out;
}

MailRecord recordOf(const Mail &mail, std::uint32_t trainerId) {
	MailRecord out = emptyMail();
	const auto put = [&](std::size_t at, std::uint32_t value, std::size_t bytes = 2) {
		for (std::size_t n = 0; n < bytes; ++n) {
			out[at + n] = static_cast<std::uint8_t>(value >> (8 * n));
		}
	};
	put(0, trainerId, sizeof trainerId);
	out[kGenderAt] = mail.gender;
	out[mailKindAt] = mail.kind;
	// The name's last place is its end mark's.
	for (std::size_t n = 0; n < std::min(mail.name.size(), kNameLetters - 1); ++n) {
		put(kNameAt + 2 * n, mail.name[n]);
	}
	std::uint32_t forms = 0;
	for (std::size_t n = 0; n < mail.icons.size(); ++n) {
		if (const auto &icon = mail.icons[n]) {
			put(kIconsAt + 2 * n, (icon->number & kNumberMask) | std::uint32_t{icon->row} << kRowShift);
			forms |= (icon->form & kFormMask) << (kFormBits * n);
		}
	}
	put(kFormsAt, forms);
	for (std::size_t n = 0; n < mail.phrases.size(); ++n) {
		const MailPhrase &p = mail.phrases[n];
		const std::size_t at = kPhrasesAt + kPhraseBytes * n;
		put(at, p.kind);
		put(at + kSentenceAt, p.sentence);
		put(at + kWordsAt, p.words[0]);
		put(at + kWordsAt + 2, p.words[1]);
	}
	return out;
}

std::optional<Mail> mailOf(const MailRecord &record) {
	if (!holdsMail(record)) {
		return std::nullopt;
	}
	const auto word = [&](std::size_t at) {
		return static_cast<std::uint16_t>(record[at] | record[at + 1] << 8);
	};
	Mail out;
	out.kind = record[mailKindAt];
	out.gender = record[kGenderAt];
	for (std::size_t n = 0; n < kNameLetters && word(kNameAt + 2 * n) != kEnd; ++n) {
		out.name.push_back(word(kNameAt + 2 * n));
	}
	for (std::size_t n = 0; n < out.icons.size(); ++n) {
		if (const std::uint16_t icon = word(kIconsAt + 2 * n); icon != kEnd) {
			out.icons[n] = MailIcon{static_cast<std::uint16_t>(icon & kNumberMask), static_cast<std::uint8_t>(icon >> kRowShift),
									static_cast<std::uint8_t>(std::size_t{word(kFormsAt)} >> (kFormBits * n) & kFormMask)};
		}
	}
	for (std::size_t n = 0; n < out.phrases.size(); ++n) {
		const std::size_t at = kPhrasesAt + kPhraseBytes * n;
		out.phrases[n] = MailPhrase{word(at), word(at + kSentenceAt), {word(at + kWordsAt), word(at + kWordsAt + 2)}};
	}
	return out;
}

}  // namespace pt::formats
