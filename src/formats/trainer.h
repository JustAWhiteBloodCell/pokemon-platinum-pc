#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "rom/bytes.h"
#include "rom/rom.h"

// Trainers and their parties (docs/re/trainers.md). A trainer's party is the party archive's member of the same number.
namespace pt::formats::trainer {

using rom::Bytes;
using rom::Error;
using rom::Result;

inline constexpr std::size_t recordSize = 20;

struct Trainer {
	bool partyMoves = false, partyItems = false;  // format bits 0 and 1
	std::uint8_t trainerClass = 0;
	std::uint8_t count = 0;  // Pokémon, up to 6
	std::array<std::uint16_t, 4> items{};
	std::uint32_t aiFlags = 0;
	std::uint8_t battleKind = 0;  // 0 or 2
};

struct Member {
	std::uint16_t difficulty = 0;  // the entry's first word: 0-255 but for one entry (trainers.md, Difficulty)
	std::uint16_t level = 0;
	std::uint16_t species = 0;  // 1-493
	std::uint8_t form = 0;
	std::uint16_t item = 0;  // when the trainer's party has items
	std::optional<std::array<std::uint16_t, 4>> moves;
	std::uint16_t last = 0;  // the entry's last word
};

[[nodiscard]] Result<Trainer> readTrainer(Bytes record);
// The party member, laid out as the trainer's format says.
[[nodiscard]] Result<std::vector<Member>> readParty(Bytes member, const Trainer &trainer);

}  // namespace pt::formats::trainer
