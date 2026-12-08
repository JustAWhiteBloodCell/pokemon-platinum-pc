#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "rom/rom.h"

// Species records, experience tables, evolutions and learnsets (docs/re/species.md).
namespace pt::formats {

using rom::Bytes;
using rom::Error;
using rom::Result;

struct SpeciesRecord {
	std::array<std::uint8_t, 6> baseStats{};  // HP, attack, defence, speed, special attack, special defence
	std::array<std::uint8_t, 2> types{};
	std::uint8_t catchRate = 0, experienceYield = 0;
	std::uint16_t effortYield = 0;  // six 2-bit fields
	std::array<std::uint16_t, 2> heldItems{};
	std::uint8_t genderRatio = 0, eggCycles = 0, friendship = 0, growthRate = 0;
	std::array<std::uint8_t, 2> eggGroups{}, abilities{};
	std::uint8_t safariFlee = 0, colour = 0;
	std::array<std::uint8_t, 13> machineMoves{};  // 100 bits
};

// Genders, and the gender ratios that fix one (species.md, Personal records: gender ratio).
inline constexpr std::uint8_t kMale = 0, kFemale = 1, kGenderless = 2;
inline constexpr std::uint8_t kAlwaysMale = 0, kAlwaysFemale = 254, kNoGender = 255;

// The gender of a Pokémon of a species with gender ratio `ratio` (species.md, 0x10) and personality `personality`: else
// female when the personality's low byte is below the ratio.
[[nodiscard]] std::uint8_t genderOf(std::uint8_t ratio, std::uint32_t personality);

// A member of pl_personal.narc (44 bytes). Items must be below `itemCount`.
Result<SpeciesRecord> readSpecies(Bytes data, std::size_t itemCount);

using ExperienceTable = std::array<std::uint32_t, 101>;  // total experience for levels 0-100
Result<ExperienceTable> readExperienceTable(Bytes data);

struct Evolution {
	std::uint16_t method = 0, parameter = 0, target = 0;
};
// A member of evo.narc: the used entries, in order. Targets must be 1 to `speciesCount`.
Result<std::vector<Evolution>> readEvolutions(Bytes data, std::size_t speciesCount);

struct LearnedMove {
	std::uint8_t level = 0;
	std::uint16_t move = 0;
};
// Member 0 of pl_pokezukan.narc: each species' number in the regional Pokédex, 0 for none (species.md, Regional
// Pokédex), indexed by species 0 to `speciesCount`.
Result<std::vector<std::uint16_t>> readRegionalDex(Bytes data, std::size_t speciesCount);

// A member of wotbl.narc, in stored order (one record of the ROM is not in level order). Moves below `moveCount`.
Result<std::vector<LearnedMove>> readLearnset(Bytes data, std::size_t moveCount);

}  // namespace pt::formats
