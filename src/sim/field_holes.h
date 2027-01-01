// The Distortion World's boulder holes (boulder-holes.md): overlay 9's table, and a boulder's fall into one.
#pragma once

#include <array>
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
// A boulder the player pushes with Strength (field-movement.md, Strength): the person by event index, and frames since
// the push began. It is on the next tile `kBoulderFrames` frames in.
struct Push {
	std::uint16_t person = 0, elapsed = 0;
	bool operator==(const Push &) const = default;
};
inline constexpr std::uint16_t boulderLook = 84, kBoulderFrames = 31;
// The table from overlay 9's bytes; an error when it runs past them or past kMostHoles rows without its end.
[[nodiscard]] rom::Result<std::vector<Hole>> parseHoles(std::span<const std::uint8_t> code);

// A hole's value picks how a boulder falls into it: kPitValue a shallow pit the boulder sinks into and stays in, as
// floor; kFirstFillValue to kLastFillValue a hole filled once (while progress bit `value` is clear); any other a hole
// it falls through.
inline constexpr std::uint32_t kPitValue = 17, kFirstFillValue = 6, kLastFillValue = 8;
enum class FallKind : std::uint8_t { Sink, Fill, Through };
[[nodiscard]] FallKind fallKind(std::uint32_t value, std::uint32_t progress);

// A boulder falling into a hole: the person by event index, its kind, a fill hole's value (0 for the others), and
// frames since it reached the hole's tile. From kFallFrom it moves each kFallEvery frames, an update; boulder k is
// id kFirstBoulderId + k (tools/harness/field_holes.py).
// - Sinking: its height drops kFallStep an update until it is at most kPitFloor, which it then takes; sound
//   kFallSound plays, and progress bit kSunkBits + k is set and bit k cleared.
// - Filling: it drops by kFillStages; on the last of those updates it moves on a tile the way it was pushed, is
//   kFillDepth below where it started, takes id kFilledId + k, sets progress bit `value` and clears bit kSunkBits + k,
//   and sound kFallSound plays. kSettleUpdates later progress bit kFigureBit - value is cleared and the zone's
//   script kFillScripts[value - kFirstFillValue] starts (FieldState::holeScript). Its picture slides a tile through the
//   first stage and shakes as it settles (apps::fallShift).
// - Falling through: it drops by kThroughStages; on their last update progress bit k is set, bit kSunkBits + k
//   cleared, and it is gone. No sound plays; the hole stays.
struct Fall {
	std::uint16_t person = 0;
	FallKind kind = FallKind::Sink;
	std::uint8_t value = 0;
	std::uint16_t elapsed = 0;
	bool operator==(const Fall &) const = default;
};
// The pits are all in zone 579, whose origin is 128 tiles up the shared space: the game's floor is 115 tiles up there,
// so 13 below the zone's own height 0, which people's heights count from here.
inline constexpr std::int32_t kFallStep = 0x8000, kPitFloor = -0xD0000;
inline constexpr std::uint16_t kFallFrom = 3, kFallEvery = 2;
inline constexpr std::uint16_t kFallSound = 0x623;
inline constexpr std::uint16_t kFirstBoulderId = 0x80, kBoulders = 3, kSunkBits = 3;
// A run of updates that each drop the boulder by `step`.
struct FallStage {
	std::uint16_t updates = 0;
	std::int32_t step = 0;
};
inline constexpr std::array<FallStage, 2> kFillStages{{{8, 0x2000}, {4, 0x4000}}};
inline constexpr std::array<FallStage, 3> kThroughStages{{{8, 0x2000}, {4, 0x4000}, {40, 0x8000}}};
inline constexpr std::int32_t kFillDepth = 0x20000;
inline constexpr std::uint16_t kFilledId = 0x90, kSettleUpdates = 32;
inline constexpr std::uint32_t kFigureBit = 21;
inline constexpr std::array<std::uint16_t, 3> kFillScripts{5, 7, 6};
// With progress bits kFirstFillValue to kLastFillValue all set, the last fill also sets kAllFilledFlag (the
// explainer's reading, `likely`).
inline constexpr std::uint16_t kAllFilledFlag = 0x9AD;
// The progress word on entering the Distortion World with that flag set: the three holes filled and 579's scenes played
// (boulder-holes.md, The word on entering). Without the flag it is kDistortionBits.
inline constexpr std::uint32_t kFilledDistortionBits = 0x1DC0;
[[nodiscard]] bool allFilled(std::uint32_t progress);
// The updates of `stages`, and the drop of update `update` of them (0 past their end).
[[nodiscard]] std::uint16_t updatesOf(std::span<const FallStage> stages);
[[nodiscard]] std::int32_t dropOf(std::span<const FallStage> stages, std::uint32_t update);

}  // namespace pt::sim
