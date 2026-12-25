#pragma once

#include <cstdint>
#include <optional>

#include "formats/berries.h"

// The berry patches' rules (docs/design/berries.md): growth with the minutes the clock passes, and what planting,
// mulch, watering and picking do to a patch. No randomness.
namespace pt::sim::berries {

using formats::berries::Growth;
using formats::berries::GrowthTable;
using formats::berries::Patch;
using formats::berries::Patches;

// A berry patch is a person of this look in a zone's events, its parameter the patch (tools/re: the 118 people of look
// 100 run script 2800, parameters 0-117 each once).
inline constexpr std::uint16_t kPatchLook = 100;
inline constexpr std::uint8_t kStagePlanted = 1, kStageSprouted = 2, kStageBerries = formats::berries::kLastStage;
// The mulch items, 95-98, kept as 1-4 (item - kMulchBase): Growth, Damp, Stable and Gooey by their effects below.
inline constexpr std::uint16_t kMulchBase = 94;
inline constexpr std::uint8_t kGrowthMulch = 1, kDampMulch = 2, kStableMulch = 3, kGooeyMulch = 4;

// How the field shows a patch (docs/re/looks.md, Look 100). The look of its plant: none before it has sprouted.
inline constexpr std::uint16_t kSproutLook = 0x1000;
[[nodiscard]] std::optional<std::uint16_t> plantLook(const Patch &p);
// Whether a look is a plant's.
[[nodiscard]] bool isPlant(std::uint16_t look);
// The soil under what is planted, by its moisture: none in a patch with nothing in it.
enum class Soil : std::uint8_t { Dry, Damp, Wet };
[[nodiscard]] std::optional<Soil> soilOf(const Patch &p);

// A stage's length in minutes: the berry's hours, 3/4 of it with kGrowthMulch and 3/2 with kDampMulch.
[[nodiscard]] std::uint32_t stageMinutes(const Growth &g, std::uint8_t mulch);
// The moisture lost each hour: the berry's, 3/2 of it with kGrowthMulch and half with kDampMulch.
[[nodiscard]] std::uint32_t dryingPerHour(const Growth &g, std::uint8_t mulch);
// How many stage lengths the berries stay ripe: 4, or 6 with kStableMulch.
[[nodiscard]] std::uint32_t ripeStages(std::uint8_t mulch);
// How many times the plant grows again before it is gone: 10, or 15 with kGooeyMulch.
[[nodiscard]] std::uint8_t regrowLimit(std::uint8_t mulch);

// Each active patch with a berry grows by `minutes`: drying each whole hour, the stages in turn, the berries' count as
// they ripen, growing again after the ripe hold, and gone past the limit or after a lifespan's minutes at once.
void grow(Patches &patches, const GrowthTable &table, std::uint32_t minutes);

// Plants berry `berry` (1-64): planted, a stage's minutes left, moisture full, all yield points, active; the mulch is
// kept.
void plant(Patch &p, std::uint8_t berry, const GrowthTable &table);
// Watered: moisture full.
void water(Patch &p);
// The mulch of item `item` (kMulchBase + 1-4), or none for an item at or below kMulchBase (0 stays 0).
void setMulch(Patch &p, std::uint16_t item);
// The berries picked, as an item and a count, and the patch emptied; none where nothing is ripe.
struct Picked {
	std::uint16_t item = 0, count = 0;
	bool operator==(const Picked &) const = default;
};
[[nodiscard]] std::optional<Picked> pick(Patch &p);

}  // namespace pt::sim::berries
