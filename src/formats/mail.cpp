#include "formats/mail.h"

namespace pt::formats {

std::optional<Mail> mailOf(const MailRecord &record) {
	constexpr std::size_t kGenderAt = 4, kNameAt = 8, kNameLetters = 8, kIconsAt = 0x18, kPhrasesAt = 0x20;
	constexpr std::size_t kPhraseBytes = 8, kSentenceAt = 2, kWordsAt = 4;
	constexpr std::uint16_t kEnd = 0xFFFF, kNumberMask = 0x0FFF;
	constexpr unsigned kRowShift = 12;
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
			out.icons[n] = MailIcon{static_cast<std::uint16_t>(icon & kNumberMask), static_cast<std::uint8_t>(icon >> kRowShift)};
		}
	}
	for (std::size_t n = 0; n < out.phrases.size(); ++n) {
		const std::size_t at = kPhrasesAt + kPhraseBytes * n;
		out.phrases[n] = MailPhrase{word(at), word(at + kSentenceAt), {word(at + kWordsAt), word(at + kWordsAt + 2)}};
	}
	return out;
}

}  // namespace pt::formats
