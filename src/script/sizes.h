#pragma once

// Route 222's size record (docs/re/script-commands/400-499.md, Commands 449-452): a member's size key and a length from
// a key and a species' height.

#include <array>
#include <cstdint>

namespace pt::script {

// The record of the largest Remoraid shown, a size key (Commands 449-452); 0x8200 on a new game.
inline constexpr std::uint16_t kSizeRecordVariable = 0x4035;

// A member's size key from its personality and IVs (battle::Battler::ivs: HP, attack, defence, speed, special attack,
// special defence, 5 bits each): with p the personality's low 16 bits and each IV's low 4 bits,
// ((attack ^ defence) × HP ^ the low byte of p) × 256 + ((special defence ^ special attack) × speed ^ the high byte),
// kept to 16 bits.
[[nodiscard]] std::uint16_t sizeKey(std::uint32_t personality, std::uint32_t ivs);

// The length the game shows for a size key and a species' height in decimetres, in tenths of an inch, by the size
// table of overlay 5.
[[nodiscard]] std::int64_t sizeTenths(std::uint16_t key, std::uint32_t height);

}  // namespace pt::script
