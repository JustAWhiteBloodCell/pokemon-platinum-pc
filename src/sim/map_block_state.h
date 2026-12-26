#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

// What the map block's kinds keep in the field state (docs/design/map-blocks.md, State).
namespace pt::sim::map_block {

inline constexpr std::size_t kLifts = 24;  // the Canalave Gym's lifts
// The Canalave Gym's zone: the field takes its walls and keeps the player's height there while 371's bits are set.
inline constexpr std::uint16_t kCanalaveGym = 35;
inline constexpr std::uint16_t kVeilstoneGym = 133;  // the bags stand in no other zone
// Whether the Canalave Gym's walls block a tile at a height (docs/design/map-blocks.md, Kind 3), by height, x and z.
using GymWalls = std::function<bool(std::int32_t y, std::int32_t x, std::int32_t z)>;

// A ride of the Canalave Gym's lift (kind 3): which lift, and the frames since it started.
struct Ride {
	std::uint8_t lift = 0;
	std::uint16_t frame = 0;
	bool operator==(const Ride &) const = default;
};

// A push of a bag of the Veilstone Gym (kind 4): the person by event index, its way (a Facing), the tiles it slides, 0
// for one that only swings, and the frames since the push.
struct BagSlide {
	std::uint16_t person = 0;
	std::uint8_t way = 0, tiles = 0;
	std::uint16_t frame = 0;
	bool operator==(const BagSlide &) const = default;
};

}  // namespace pt::sim::map_block
