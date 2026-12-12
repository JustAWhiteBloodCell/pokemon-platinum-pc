#pragma once

// 585's word list (script-commands/500-599.md, Command 585): member 0 of resource/eng/pms_aikotoba/pms_aikotoba.narc,
// u32s whose low 16 bits are phrase-word ids, in the file's order.

#include <array>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include "rom/bytes.h"
#include "script/runner.h"

namespace pt::script {

inline constexpr const char *kPhraseWordListPath = "resource/eng/pms_aikotoba/pms_aikotoba.narc";

// The word banks in the ids' order, and how many ids each takes (field-menus.md, The phrase screen); an id's low 12
// bits count through them.
inline constexpr std::array<std::uint16_t, 11> kWordBanks{412, 648, 624, 611, 439, 440, 441, 442, 443, 444, 445};
inline constexpr std::array<std::uint16_t, 11> kWordCounts{496, 468, 18, 124, 38, 38, 107, 104, 47, 32, 23};
inline constexpr std::uint16_t kWordIdBits = 0x0FFF;

// A word id's message bank and entry in it, or none for an id past the banks.
[[nodiscard]] std::optional<std::pair<std::uint16_t, std::uint16_t>> phraseWordEntry(std::uint16_t id);

// The ids, in order. Refuses an empty member and one whose length is not a whole number of u32s.
Result<std::vector<std::uint16_t>> readPhraseWordList(rom::Bytes member);

}  // namespace pt::script
