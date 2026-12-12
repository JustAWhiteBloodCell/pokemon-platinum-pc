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

}  // namespace pt::script
