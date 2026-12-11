#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "rom/bytes.h"
#include "rom/rom.h"
#include "script/state.h"

// The items a shop of commands 327 and 328 sells, from the ARM9 code (script-commands/300-399.md, Commands 328 and 327).
namespace pt::script {

// 327's table: a u16 item and a u16 level per pair; it sells the items whose level the badge count reaches.
inline constexpr rom::CodeTable kBadgeMart{std::nullopt, 0xEBAFC};
inline constexpr std::size_t kBadgeMartPairs = 19;
// The highest level sold, by the count of badges 0-8.
inline constexpr std::array<std::uint16_t, 9> kBadgeMartLevels{1, 2, 2, 3, 3, 4, 4, 5, 6};

// The items `shop` sells, in the order the game lists them, given the badges (a bit each): 328's list as
// formats::item::readMartList reads it, or 327's badge mart. Refuses what that refuses, and a badge table outside the
// code.
[[nodiscard]] Result<std::vector<std::uint16_t>> shopItems(rom::Bytes arm9, std::uint32_t ramAddress, const Shop &shop,
														   std::uint8_t badges);

}  // namespace pt::script
