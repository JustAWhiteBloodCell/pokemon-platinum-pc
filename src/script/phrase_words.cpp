// 585's word list (script-commands/500-599.md, Command 585).

#include "script/phrase_words.h"

#include <format>

namespace pt::script {

Result<std::vector<std::uint16_t>> readPhraseWordList(rom::Bytes member) {
	constexpr std::size_t kEntryBytes = 4;
	if (member.empty() || member.size() % kEntryBytes != 0) {
		return std::unexpected(Error{std::format("the phrase word list is {} bytes, not whole u32s", member.size())});
	}
	std::vector<std::uint16_t> ids;
	for (std::size_t at = 0; at < member.size(); at += kEntryBytes) {
		ids.push_back(rom::le16(member, at));
	}
	return ids;
}

std::optional<std::pair<std::uint16_t, std::uint16_t>> phraseWordEntry(std::uint16_t id) {
	std::uint16_t n = id & kWordIdBits;
	for (std::size_t b = 0; b < kWordCounts.size(); ++b) {
		if (n < kWordCounts[b]) {
			return std::pair{kWordBanks[b], n};
		}
		n = static_cast<std::uint16_t>(n - kWordCounts[b]);
	}
	return std::nullopt;
}

}  // namespace pt::script
