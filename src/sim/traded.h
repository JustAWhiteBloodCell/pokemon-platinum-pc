#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// An in-game trade's saved part (docs/re/trade.md, The swap), apart from sim/trade.h so that the saved state can hold it.
namespace pt::sim::trade {

inline constexpr std::uint16_t kMetPlace = 2001;  // a traded Pokémon's met place, in both of the entry's fields
inline constexpr std::size_t kNameLength = 11, kTrainerNameLength = 8;

// What a saved entry keeps of a traded Pokémon beyond its battler: the other trainer's name (character codes, 0xFFFF
// after the last), gender and language, the contest values, and the level it was met at.
struct Traded {
	std::uint32_t personality = 0;
	std::array<std::uint16_t, kTrainerNameLength> trainerName{};
	std::uint8_t trainerGender = 0, language = 0, level = 0;
	std::array<std::uint8_t, 5> contest{};
	bool operator==(const Traded &) const = default;
};

}  // namespace pt::sim::trade
