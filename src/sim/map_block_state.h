#pragma once

#include <cstddef>
#include <cstdint>

// What the map block's kinds keep in the field state (docs/design/map-blocks.md, State).
namespace pt::sim::map_block {

inline constexpr std::size_t kLifts = 24;  // the Canalave Gym's lifts

// A ride of the Canalave Gym's lift (kind 3): which lift, and the frames since it started.
struct Ride {
	std::uint8_t lift = 0;
	std::uint16_t frame = 0;
	bool operator==(const Ride &) const = default;
};

}  // namespace pt::sim::map_block
