// The map block as a save holds it, section 10 + 0x700 (docs/re/map-blocks.md, In a save).
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "script/state.h"

namespace pt::script {

enum class MapBlockKind : std::uint8_t {
	None = 0, Water = 1, Hearthome = 2, Canalave = 3, Veilstone = 4, Walkways = 5, Tram = 6, Lift = 7, Eterna = 8,
	Distortion = 9
};

// The kind the zone's entry script gives the block; `None` for the other zones.
[[nodiscard]] MapBlockKind mapBlockKindOf(std::uint16_t zone);

// The kind the state holds for a player in `zone`.
[[nodiscard]] MapBlockKind mapBlockHeld(const ScriptState &s, std::uint16_t zone);

// The block's bytes for a save made in `zone`; where the state holds no kind, the bytes play started from.
[[nodiscard]] std::optional<std::array<std::uint8_t, kSpecialSlotSize>> mapBlockBytes(const ScriptState &s,
																					  std::uint16_t zone);

// Takes a save's block into the state. False, and the state left as it is, where the zone's kind is another or a value
// is out of its range.
[[nodiscard]] bool takeMapBlock(ScriptState &s, std::uint16_t zone, std::span<const std::uint8_t, kSpecialSlotSize> bytes);

}  // namespace pt::script
