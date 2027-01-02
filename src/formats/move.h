#pragma once

#include <cstdint>
#include <vector>

#include "rom/bytes.h"
#include "rom/rom.h"

// Moves and the type table (docs/re/moves.md). Field names say what the layout shows; what the game does with most
// fields is a harness question.
namespace pt::formats::move {

using rom::Bytes;
using rom::Error;
using rom::Result;

inline constexpr std::size_t recordSize = 16;
inline constexpr std::uint8_t typeCount = 18;

// A bit of `flags`: the HP boxes stay while the move's animation plays; without it they are gone (docs/re/moves.md).
inline constexpr std::uint8_t kKeepsHpBoxes = 0x40;
// Another: no Pokémon has its shadow while it plays.
inline constexpr std::uint8_t kNoShadows = 0x80;

struct Move {
	std::uint16_t effect = 0;  // a script number of the effect archive (battle-scripts.md)
	std::uint8_t kind = 0;     // 0-2; power is 0 exactly when it is 2
	// the record's byte; wider for the powers a battle works out (battle-moves.md, Rollout)
	std::uint16_t power = 0;
	std::uint8_t type = 0;
	std::uint8_t accuracy = 0;  // up to 100
	std::uint8_t pp = 0;
	std::uint8_t effectChance = 0;  // up to 100
	std::uint16_t target = 0;       // 0 or one bit
	std::int8_t priority = 0;
	std::uint8_t flags = 0;  // kKeepsHpBoxes and kNoShadows among them
	std::uint8_t contestEffect = 0;
	std::uint8_t contestKind = 0;
};

[[nodiscard]] Result<Move> readMove(Bytes record);

struct TypeRow {
	std::uint8_t attacker = 0, defender = 0;
	std::uint8_t factor = 0;  // in tenths: 0, 5 or 20
};

// The rows before and after the table's one split mark.
struct TypeTable {
	std::vector<TypeRow> rows;
	std::size_t split = 0;  // rows before the mark
};

// The table in the battle overlay, read from `at` (an offset into the overlay's bytes) to its end mark.
[[nodiscard]] Result<TypeTable> readTypeTable(Bytes overlay, std::size_t at);
// Where it is: the battle overlay's number and the RAM address of the table (moves.md, Type table).
inline constexpr std::uint32_t kTypeTableOverlay = 16;
inline constexpr std::uint32_t kTypeTableOffset = 0x33B94;  // in the overlay

}  // namespace pt::formats::move
