#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "formats/roamer_ways.h"
#include "sim/battle/data.h"
#include "sim/battle/state.h"
#include "sim/rng.h"

// The roaming Pokémon: made, moved, met and left (docs/re/encounters.md, Roaming Pokémon).
namespace pt::sim::roamers {

inline constexpr std::size_t kRoamers = 6;

struct Roamer {
	std::uint16_t zone = 0;
	std::uint32_t ivs = 0, personality = 0;
	std::uint16_t species = 0, hp = 0;
	std::uint8_t level = 0, status = 0;
	bool active = false;
	std::uint8_t entry = 0;  // of formats::RoamerWays: the zone's
	bool operator==(const Roamer &) const = default;
};

struct Roamers {
	std::array<Roamer, kRoamers> each{};
	// The player's zone when the roamers last moved, and the one before it, which they stay out of.
	std::uint16_t present = 0, previous = 0;
	bool operator==(const Roamers &) const = default;
};

// Starts roamer `which` (command 540): its Pokémon and its zone, from the field's generator.
[[nodiscard]] battle::Result<void> start(Roamers &roamers, std::uint8_t which, const formats::RoamerWays &ways,
										 Lcg &field, const battle::Data &data);

// The player walked into `zone`: each roamer moves. Not to be called during a Great Marsh visit.
void entered(Roamers &roamers, std::uint16_t zone, const formats::RoamerWays &ways, Lcg &field);

// The player came into `zone` by a warp: the zones are kept, and no roamer moves.
void noted(Roamers &roamers, std::uint16_t zone);

// The draws that decide whether a wild battle in `zone` is with a roamer, and with which.
[[nodiscard]] std::optional<std::size_t> met(const Roamers &roamers, std::uint16_t zone, Lcg &field);

// Whether a loaded record can be played: any that is not active, and an active one with an entry of the table, a species
// and a level. Its HP is not asked.
[[nodiscard]] bool sound(const Roamer &roamer);

// The roamer's Pokémon as its record has it, its HP from 1 to its most; an error for a species the ROM does not have.
[[nodiscard]] battle::Result<battle::Battler> pokemonOf(const Roamer &roamer, const battle::Data &data);

// A wild battle against `foe` in `zone` is over, `gone` if it was caught or fell: its record is cleared, or keeps the HP
// and the status, and the zone's roamers leave it, as they do at times after any other wild Pokémon.
void battleOver(Roamers &roamers, const battle::Battler &foe, bool gone, std::uint16_t zone,
				const formats::RoamerWays &ways, Lcg &field);

}  // namespace pt::sim::roamers
