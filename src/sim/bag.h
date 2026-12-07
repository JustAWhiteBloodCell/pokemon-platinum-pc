#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "formats/save.h"
#include "rom/rom.h"

// The bag's rules: which pocket an item goes in, how many fit, adding and taking (docs/re/items.md, The bag's rules).
namespace pt::sim::bag {

using rom::Result;

// Each pocket's slots in order, without empty ones, as formats::Save::pockets.
using Bag = std::array<std::vector<formats::ItemSlot>, formats::pocketCount>;

inline constexpr std::uint16_t machineLimit = 99, limit = 999;

// `pockets` gives each item's pocket; an item it does not name is refused. Only the item's own pocket is looked in.

// The count in the first slot of its pocket that holds `item`, 0 if none does.
[[nodiscard]] Result<std::uint16_t> count(const Bag &bag, std::span<const std::uint8_t> pockets, std::uint16_t item);

// Whether `n` more of `item` fit: within the limit in the first slot that holds it, or else in a free slot, where the
// limit is not checked.
[[nodiscard]] Result<bool> room(const Bag &bag, std::span<const std::uint8_t> pockets, std::uint16_t item,
                                std::uint16_t n);

// Adds `n` of `item` to the first slot that holds it, or else to a new slot at the pocket's end; the TMs' and the
// berries' pockets are then sorted by item. Refused when they do
// not fit; the bag is then unchanged.
[[nodiscard]] Result<void> add(Bag &bag, std::span<const std::uint8_t> pockets, std::uint16_t item, std::uint16_t n);

// Takes `n` of `item` from the first slot that holds it, dropping the slot when it empties. Refused when that slot
// holds fewer; the bag is then unchanged.
[[nodiscard]] Result<void> take(Bag &bag, std::span<const std::uint8_t> pockets, std::uint16_t item, std::uint16_t n);

}  // namespace pt::sim::bag
