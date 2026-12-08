#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "formats/trade.h"
#include "sim/battle/data.h"
#include "sim/battle/state.h"
#include "sim/wild.h"

// An in-game trade's swap (docs/re/trade.md, The swap): the other trainer's Pokémon, built from its record, takes the
// place of the party member given.
namespace pt::sim::trade {

using rom::Result;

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

struct Received {
	battle::Battler pokemon;
	Traded traded;
};

// The Pokémon of `record` at `level` (the given member's): the record's species, personality, IVs, trainer id and
// held item, the experience of the level, moves, stats and ability as for a given Pokémon, and `nickname`; the
// trainer's name, gender, language and contest values in Traded. The names are character codes without their end.
// Refused: a species or growth rate the data does not have, a level outside 1-100, a name too long for the entry.
[[nodiscard]] Result<Received> received(const formats::trade::Record &record, std::uint8_t level,
                                        std::span<const std::uint16_t> nickname,
                                        std::span<const std::uint16_t> trainerName, const battle::Data &data);

// Trade `record` for party member `slot`: the received Pokémon replaces it, and its species' caught and seen bits are
// set. Returns what the save keeps of it. Refused: a slot past the party, and what `received` refuses. The record's
// wanted species is not checked: the script compares it first.
[[nodiscard]] Result<Traded> swap(wild::State &state, std::uint8_t slot, const formats::trade::Record &record,
                                  std::span<const std::uint16_t> nickname, std::span<const std::uint16_t> trainerName,
                                  const battle::Data &data);

}  // namespace pt::sim::trade
