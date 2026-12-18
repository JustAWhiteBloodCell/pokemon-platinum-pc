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

// A bag of the Veilstone Gym sliding (kind 4): the person by event index, its way (a Facing), the tiles it slides,
// and the frames since the push.
struct BagSlide {
	std::uint16_t person = 0;
	std::uint8_t way = 0, tiles = 0;
	std::uint16_t frame = 0;
	bool operator==(const BagSlide &) const = default;
};

}  // namespace pt::sim::map_block
