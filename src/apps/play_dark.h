#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "render/types.h"
#include "sim/field_motion.h"

// The Hearthome Gym's dark rooms (docs/re/map-blocks.md, Kind 2): the fog that makes the dark, and the beams of light.
namespace pt::apps {

[[nodiscard]] bool isDarkRoom(std::uint16_t zone);
// The zone's own fog, not its weather's; lighter with the gym's badge. `badges` has a bit per badge.
[[nodiscard]] std::optional<render::Fog> zoneFog(std::uint16_t zone, std::uint8_t badges);

inline constexpr std::uint32_t kBeamModel = 115, kBeamMoves = 199;  // of fldeff.narc
inline constexpr std::uint16_t kBeamSight = 1;                      // trainers of this sight kind have one
inline constexpr std::int32_t kPlayerBeam = 2, kLongestBeam = 5;    // tiles; a trainer's is the range of its sight

// Where a beam's model goes, whose tip is up and whose wide end is at its origin.
struct Beam {
	std::array<float, 3> place{};  // of the wide end, from the ground under its person, in units
	float wide = 1, length = 1;    // of the model's
	bool operator==(const Beam &) const = default;
};
// A beam that reaches `tiles`, in tenths of a tile rounded down.
[[nodiscard]] Beam beamOf(sim::Facing facing, float tiles);
// A point of the model turned the way its person faces: the tip comes to them.
[[nodiscard]] std::array<float, 3> turnBeam(sim::Facing facing, const std::array<float, 3> &at);

}  // namespace pt::apps
