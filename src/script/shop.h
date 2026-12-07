#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "rom/bytes.h"
#include "script/state.h"

// The items a shop of commands 327 and 328 sells, from the ARM9 code (game-scripts.md, Commands 328 and 327).
namespace pt::script {

// 328's lists: a word per list, the address of its items, each a u16, ended by 0xFFFF.
inline constexpr std::uint32_t martListsAddress = 0x02100B1C;
inline constexpr std::size_t martLists = 20, mostMartItems = 64;
// 327's table: a u16 item and a u16 level per pair; it sells the items whose level the badge count reaches.
inline constexpr std::uint32_t badgeMartAddress = 0x020EBAFC;
inline constexpr std::size_t badgeMartPairs = 19;
// The highest level sold, by the count of badges 0-8.
inline constexpr std::array<std::uint16_t, 9> badgeMartLevels{1, 2, 2, 3, 3, 4, 4, 5, 6};

// The items `shop` sells, in the order the game lists them, given the badges (a bit each). Refuses tables and lists
// outside the code, a list number past the last, and a list longer than `mostMartItems`.
[[nodiscard]] Result<std::vector<std::uint16_t>> shopItems(rom::Bytes arm9, std::uint32_t ramAddress, const Shop &shop,
														   std::uint8_t badges);

}  // namespace pt::script
