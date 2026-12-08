#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "rom/bytes.h"
#include "rom/rom.h"
#include "script/state.h"

// The trainer score that command 608 adds to, from the ARM9 code (game-scripts.md, Command 608).
namespace pt::script {

// A u16 of points for each event 608 names.
inline constexpr rom::CodeTable kScorePoints{std::nullopt, 0xE5C68};
inline constexpr std::size_t kScoreEvents = 51;

// The points of every event, in order. Refused: a table outside the code.
[[nodiscard]] Result<std::vector<std::uint16_t>> scorePoints(rom::Bytes arm9);

}  // namespace pt::script
