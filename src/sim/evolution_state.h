#pragma once

#include <cstdint>
#include <optional>

// An evolution's saved parts (docs/re/evolution.md), apart from sim/evolution.h so that the saved state can hold them.
namespace pt::sim::evolution {

// The member that evolves, from the check to the end of its scene.
struct Evolving {
	std::uint8_t member = 0;
	std::uint16_t from = 0, to = 0;  // the species
	std::uint8_t method = 0;         // evolution::Method
	bool changed = false;            // the species has changed: its moves are offered next
	std::uint16_t nextMove = 0;      // the entry of the new species' learnset to look at next
	std::optional<std::uint16_t> asked;  // a move that waits for a slot to take, or to be given up
	bool operator==(const Evolving &) const = default;
};

// A Pokémon evolved in play: its saved entry is found under the species it had.
struct Evolved {
	std::uint32_t personality = 0, trainerId = 0;
	std::uint16_t from = 0, to = 0;
	bool copy = false;  // the second Pokémon Method::LevelAndCopy leaves, which shares the first one's personality
	bool operator==(const Evolved &) const = default;
};

}  // namespace pt::sim::evolution
