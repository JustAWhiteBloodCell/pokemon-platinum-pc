#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "rom/rom.h"
#include "sim/field.h"
#include "sim/map_block_state.h"

// The map block's kinds the field plays (docs/design/map-blocks.md). Kind 3: the Canalave Gym's lifts and walls
// (docs/re/map-blocks.md, Kind 3).
namespace pt::sim::map_block {

template <typename T>
using Result = std::expected<T, rom::Error>;

// A lift's tile: x, height in tiles, z.
struct Spot {
	std::uint8_t x = 0, height = 0, z = 0;
	bool operator==(const Spot &) const = default;
};

// How a lift moves between its ends, by its model.
enum class Way : std::uint8_t { AlongZ, AlongX, Rise };

// A lift of overlay 8's table: its way, its ends for bit 0 and bit 1, and the floor of each.
struct Lift {
	Way way = Way::Rise;
	std::array<Spot, 2> ends{};
	std::array<std::uint8_t, 2> floors{};
};

inline constexpr std::size_t kFloors = 4, kGridSide = 32, kFloorTiles = 10;
using Grid = std::array<std::uint8_t, kGridSide * kGridSide>;  // 1 blocks

struct Canalave {
	std::array<Lift, kLifts> lifts{};
	std::array<Grid, kFloors> grids{};
};

// Overlay 8's tables at their offsets (map-blocks.md, Kind 3).
inline constexpr rom::CodeTable kLiftTable{8, 0x0224CB68 - 0x02249960};
inline constexpr rom::CodeTable kWallGrids{8, 0x0224D035 - 0x02249960};
inline constexpr std::size_t kLiftBytes = 16;

// The tables from their bytes: 24 lift records, then 4 grids. Refused: short tables, a model that is no lift, a
// tile off the grid, a floor past 3.
[[nodiscard]] Result<Canalave> parseCanalave(std::span<const std::uint8_t> lifts, std::span<const std::uint8_t> grids);
[[nodiscard]] Result<Canalave> readCanalave(const rom::Image &image);

// The floor a height is on: its tiles / 10; none past the last.
[[nodiscard]] std::optional<std::uint8_t> floorOf(std::int32_t y);

// Whether the gym's walls block a tile at the player's height: the floor's grid, in place of the map's collision.
[[nodiscard]] bool blocks(const Canalave &gym, std::int32_t y, std::int32_t x, std::int32_t z);

// The lift whose end for its bit is the player's tile and height, if any.
[[nodiscard]] std::optional<std::uint8_t> liftAt(const Canalave &gym, std::uint32_t bits, const FieldState &field);

// Starts lift `lift`'s ride: its bit flips at once.
void startRide(FieldState &field, std::uint32_t &bits, std::uint8_t lift);

// A frame of the ride: a rise moves the player 0.5 tile every other frame, a slide one tile every 4 frames, toward
// the end the bit now names. Returns whether the ride goes on; at its end `field.liftRide` is cleared.
bool rideFrame(const Canalave &gym, std::uint32_t bits, FieldState &field);

}  // namespace pt::sim::map_block
