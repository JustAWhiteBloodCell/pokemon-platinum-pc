// The Distortion World's boulder holes (boulder-holes.md): overlay 9's table, and a boulder's fall into one.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "rom/rom.h"

namespace pt::sim {

// Overlay 9's hole table at kHoleTable (RAM 0x0225311C, the overlay loaded at 0x02249960): rows of a u32 zone, an s16
// x, an s16 z and a u32 value, until a row of zone kHolesEnd (the zone count).
inline constexpr std::size_t kHoleTable = 0x97BC, kHoleRowSize = 12, kMostHoles = 64;
inline constexpr std::uint32_t kHolesEnd = 593;
struct Hole {
	std::uint16_t zone = 0;
	std::int32_t x = 0, z = 0;
	std::uint32_t value = 0;
	bool operator==(const Hole &) const = default;
};
// The table from overlay 9's bytes; an error when it runs past them or past kMostHoles rows without its end.
[[nodiscard]] rom::Result<std::vector<Hole>> parseHoles(std::span<const std::uint8_t> code);

// A hole's value picks how a boulder falls into it: kPitValue a shallow pit the boulder sinks into and stays in, as
// floor; kFirstFillValue to kLastFillValue a hole filled once (while progress bit `value` is clear); any other a hole
// it falls through.
inline constexpr std::uint32_t kPitValue = 17, kFirstFillValue = 6, kLastFillValue = 8;
enum class FallKind : std::uint8_t { Sink, Fill, Through };
[[nodiscard]] FallKind fallKind(std::uint32_t value, std::uint32_t progress);

// A boulder falling into a hole: the person by event index, its kind, and frames since it reached the hole's tile.
// Sinking, its height drops kFallStep every kFallEvery frames from kFallFrom until it is at most kPitFloor, which it then
// takes; sound kFallSound plays, its movement code becomes kSunkMovement, and boulder k (id kFirstBoulderId + k) sets
// progress bit kSunkBits + k and clears bit k (tools/harness/field_holes.py).
struct Fall {
	std::uint16_t person = 0;
	FallKind kind = FallKind::Sink;
	std::uint16_t elapsed = 0;
	bool operator==(const Fall &) const = default;
};
inline constexpr std::int32_t kFallStep = 0x8000, kPitFloor = 0x730000;
inline constexpr std::uint16_t kFallFrom = 3, kFallEvery = 2;
inline constexpr std::uint16_t kFallSound = 0x623, kSunkMovement = 0x244;
inline constexpr std::uint16_t kFirstBoulderId = 0x80, kBoulders = 3, kSunkBits = 3;

}  // namespace pt::sim
