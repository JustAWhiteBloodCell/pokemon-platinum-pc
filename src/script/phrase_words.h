#pragma once

// 585's word list (script-commands/500-599.md, Command 585): member 0 of resource/eng/pms_aikotoba/pms_aikotoba.narc,
// u32s whose low 16 bits are phrase-word ids, in the file's order.

#include <cstdint>
#include <vector>

#include "rom/bytes.h"
#include "script/runner.h"

namespace pt::script {

inline constexpr const char *kPhraseWordListPath = "resource/eng/pms_aikotoba/pms_aikotoba.narc";

// The ids, in order. Refuses an empty member and one whose length is not a whole number of u32s.
Result<std::vector<std::uint16_t>> readPhraseWordList(rom::Bytes member);

}  // namespace pt::script
