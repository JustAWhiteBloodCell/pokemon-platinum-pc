#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "rom/rom.h"

// The Pokédex's lists (docs/re/pokedex.md): heights, weights, shapes, the orders and the groups the screen sorts and
// filters by, and the regional order.
namespace pt::formats::dex {

using rom::Bytes;
using rom::Result;

inline constexpr std::size_t speciesCount = 493;
inline constexpr std::size_t listMembers = 58;  // zukan_data.narc and zukan_data_gira.narc
inline constexpr std::size_t shapeCount = 14, initialGroups = 9, typeGroups = 17;

using Species = std::vector<std::uint16_t>;

struct Lists {
	std::vector<std::uint32_t> height, weight;  // by species 0-493: decimetres and hectograms
	std::vector<std::uint8_t> shape;            // by species, 0-13
	Species national, regional, byName, heaviest, lightest, tallest, shortest;
	std::array<Species, initialGroups> initials;  // member 13 split by the names' first letters
	std::array<Species, typeGroups> types;        // types 0-17 but 9, each in national order
	std::array<Species, shapeCount> shapes;       // each in national order
};

// The members of zukan_data.narc (or its Giratina twin), in order. Refused: another count, a member of the wrong
// size, a species outside 1-493 or listed twice in one list, a shape past 13.
Result<Lists> readLists(std::span<const Bytes> members);

// shinzukan.narc's member: regional number n's species at n, 1 on; entry 0 is not a number's and is dropped. Refused:
// an odd size, fewer than two words, a species outside 1-493 or listed twice.
Result<Species> readRegionalOrder(Bytes data);

}  // namespace pt::formats::dex
