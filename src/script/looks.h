#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "rom/bytes.h"
#include "rom/rom.h"
#include "script/runner.h"
#include "script/state.h"

// The looks the player may take (script-commands/200-299.md, Commands 217 and 340-342; new-game.md), from the ARM9 code.
namespace pt::script {

// By the trainer id's low three bits, four u32 rows: each an index into the gender's looks.
inline constexpr rom::CodeTable kLookTable{std::nullopt, 0xED770};
// 12-byte records, eight per gender: the look's id (u32 at +0) and the trainer class that names it (u32 at +4).
inline constexpr rom::CodeTable kLookRecords{std::nullopt, 0xED7F0};
inline constexpr std::size_t kLookGenders = 2, kLooksPerGender = 8, kLookTableRows = 8;

struct LookTables {
	std::array<std::array<Look, kLooksPerGender>, kLookGenders> looks{};
	std::array<std::array<std::uint8_t, kLookRows>, kLookTableRows> rows{};
};

// Both tables. Refused: a table outside the code, a row index past a gender's looks, a look id past a byte or a class
// past a u16.
[[nodiscard]] Result<LookTables> readLooks(rom::Bytes arm9);
// The four looks a player of `trainerId` and `gender` (below kLookGenders) is offered, in their rows.
[[nodiscard]] std::array<Look, kLookRows> offeredLooks(const LookTables &t, std::uint32_t trainerId, std::uint8_t gender);

}  // namespace pt::script
