#pragma once

#include <array>
#include <cstdint>

// Moves whose Pokémon itself is posed by a rule of the pass alone: pecks, charges, splashes
// (docs/design/move-pictures.md, Poses). A pass is one of the script's, two frames.
namespace pt::apps {

enum class PoseKind : std::uint8_t { Pecked, Drills, Calls, Splashes, Sways, Charges, Charged, Bends, Vanishes, Strains, Squeezes, Butts };

// For the player's move; a foe's has `right`, `angle` and `about` the other way, but not with `onFoot`.
struct Pose {
	std::array<std::int32_t, 2> at{};		// dots right and down of its place
	std::uint32_t wide = 256, high = 256;	// of 256, about its picture's middle
	bool onFoot = false;					// or its foot
	std::int32_t angle = 0;					// clockwise, of 65,536
	std::int32_t about = 0, lower = 0;		// the point it turns about, right of its middle and under it
	std::uint8_t strength = 0;				// of 16, of `colour`
	std::uint16_t colour = 0x7FFF;			// white
	bool operator==(const Pose &) const = default;
};
[[nodiscard]] Pose poseAt(PoseKind kind, std::int32_t pass);
// Whether a kind has a colour of its own; the others leave the Pokémon's.
[[nodiscard]] bool poseTints(PoseKind kind);
// The passes until the script goes on.
[[nodiscard]] std::int32_t posePasses(PoseKind kind);

}  // namespace pt::apps
