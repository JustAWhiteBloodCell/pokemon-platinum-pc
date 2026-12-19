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
	// Members 3-10, a u16 by species: the size page's pictures (pokedex-screen.md, The size page). For a boy member 6
	// is the Pokémon's scale and 5 the trainer's (256 / value), 10 and 9 their y offsets in pixels; for a girl 4, 3, 8
	// and 7.
	std::array<std::vector<std::uint16_t>, 8> sizes;
	Species national, regional, byName, heaviest, lightest, tallest, shortest;
	std::array<Species, initialGroups> initials;  // member 13 split by the names' first letters
	std::array<Species, typeGroups> types;        // types 0-17 but 9, each in national order
	std::array<Species, shapeCount> shapes;       // each in national order
};

// The members of zukan_data.narc (or its Giratina twin), in order. Refused: another count, a member of the wrong
// size, a species outside 1-493 or listed twice in one list, a shape past 13.
Result<Lists> readLists(std::span<const Bytes> members);

// Save section 7, the Pokédex's records (docs/re/pokedex.md, The save). Offsets in the comments are the section's.
inline constexpr std::size_t recordSize = 0x324;
inline constexpr std::uint32_t recordMark = 0xBEEFCAFE;
inline constexpr std::size_t unownLetters = 28, languageBytes = 0x1F0;

// Species n at bit (n - 1) % 8 of byte (n - 1) / 8. The last byte of `caught` and of `seen` holds Deoxys's forms.
using Bits = std::array<std::uint8_t, 0x40>;

struct Record {
	Bits caught{}, seen{};                  // +0x04, +0x44; caught counts only with the seen bit
	Bits gender{}, otherGender{};           // +0x84 the first seen, +0xC4 another; 1 female
	std::uint32_t spinda = 0;               // +0x104, the first Spinda's personality
	std::uint8_t shellos = 0xFF, gastrodon = 0xFF;  // +0x108, two forms of a bit each
	std::uint8_t burmy = 0xFF, wormadam = 0xFF;     // +0x10A, three forms of 2 bits each, 3 none
	std::array<std::uint8_t, unownLetters> unown{};  // +0x10C, letters in the order seen, 0xFF none
	std::array<std::uint8_t, languageBytes> languages{};  // +0x128 + species: a bit per language caught
	std::uint8_t genderPage = 0, foreignEntries = 0, given = 0, national = 0;  // +0x318-0x31B
	std::uint32_t rotom = 0xFFFFFFFF;               // +0x31C, six forms of 3 bits each, 7 none
	std::uint8_t shaymin = 0xFF, giratina = 0xFF;   // +0x320, as Shellos
	std::array<std::uint8_t, 2> rest{};             // +0x322
	Record();
	bool operator==(const Record &) const = default;
};

// Refused: another size, or a first word other than the mark.
Result<Record> readRecord(Bytes section);
std::array<std::uint8_t, recordSize> writeRecord(const Record &r);

// zukan_enc_platinum.narc (docs/re/pokedex.md, The area data): after 4 members, 10 groups of a list for each species
// 0-494, each list the area numbers 1-50 in rising order.
inline constexpr std::size_t areaGroups = 10, areaFirst = 4, areaSpecies = speciesCount + 2, areaLimit = 51;
using Areas = std::array<std::vector<std::vector<std::uint8_t>>, areaGroups>;  // [group][species]

// Refused: another member count, a list not of u32 words, not ending in 0, or with a number outside 1-50 or out of
// order.
Result<Areas> readAreas(std::span<const Bytes> members);

// shinzukan.narc's member: regional number n's species at n, 1 on; entry 0 is not a number's and is dropped. Refused:
// an odd size, fewer than two words, a species outside 1-493 or listed twice.
Result<Species> readRegionalOrder(Bytes data);

}  // namespace pt::formats::dex
