#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "formats/save_parts.h"
#include "rom/rom.h"
#include "sim/rng.h"

// The honey trees (docs/re/script-commands/200-299.md, Commands 295-298): 21 zones have one, each with a record in the
// save. All draws are the field generator's.
namespace pt::sim::honey {

// The trees' zones, by tree.
inline constexpr rom::CodeTable kZoneTable{5, 0x2E834};  // 0x021FF5B4 in RAM
using Zones = std::array<std::uint16_t, formats::honeyTrees>;
// The lists' species, by list and slot.
inline constexpr std::size_t kLists = 3, kSlots = 6;
using Species = std::array<std::array<std::uint16_t, kSlots>, kLists>;
struct Tables {
	Zones zones{};
	Species species{};
};
[[nodiscard]] rom::Result<Tables> readTables(const rom::Image &image);
// One list's species, from its member of arc/encdata_ex.narc.
[[nodiscard]] rom::Result<std::array<std::uint16_t, kSlots>> parseList(rom::Bytes member);

// The model of a tree's prop, and the script that A starts before it, facing up.
inline constexpr std::uint32_t kTreeModel = 0x1A;
inline constexpr std::uint16_t kTreeScript = 2008;

// The tree in `zone`; none where the zone has none.
[[nodiscard]] std::optional<std::size_t> treeOf(const Zones &zones, std::uint16_t zone);

// What 296 tells of a tree.
enum class Tree : std::uint8_t { Bare = 1, Waiting = 2, Ready = 3 };
[[nodiscard]] Tree look(const formats::HoneyTree &tree);

// The four trees where the rare group comes, from the trainer's full id.
[[nodiscard]] std::array<std::size_t, 4> specialTrees(std::uint32_t trainerId);

// 295: honey on `tree`. Draws once to four times.
void slather(formats::Honey &honey, std::size_t tree, std::uint32_t trainerId, Lcg &field);

// Whether the party's first member, with `ability`, makes a tree's Pokémon come at the highest level half of the time.
[[nodiscard]] bool raisesLevels(std::uint8_t ability);
// The Pokémon 297 meets on `tree`, its level drawn. An error, with no draw, for a list or slot past the tables'.
struct Met {
	std::uint16_t species = 0;
	std::uint8_t level = 0;
};
[[nodiscard]] rom::Result<Met> meet(const Species &species, const formats::HoneyTree &tree, bool highLevels, Lcg &field);

// The clock's minutes pass for every tree.
void pass(formats::Honey &honey, std::uint32_t minutes);

}  // namespace pt::sim::honey
