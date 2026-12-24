#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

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

// A lift of overlay 8's table: its way and model, its ends for bit 0 and bit 1, and the floor of each.
struct Lift {
	Way way = Way::Rise;
	std::uint32_t model = 0;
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

// What is drawn of the gym's own models (map-blocks.md, What is drawn): the floors above the ground and the lifts, less
// the ones over the player. A place is in the field's units, the lift ridden where the player is.
struct GymModel {
	std::uint32_t model = 0;
	std::array<std::int32_t, 3> at{};
	bool operator==(const GymModel &) const = default;
};
[[nodiscard]] std::vector<GymModel> gymModels(const Canalave &gym, std::uint32_t bits, const FieldState &field);

// Kind 4: the Veilstone Gym's bags (docs/re/map-blocks.md, Kind 4).

// A bag's tile, as its object's record holds it.
struct BagTile {
	std::uint8_t x = 0, z = 0;
	bool operator==(const BagTile &) const = default;
};

inline constexpr std::size_t kPushable = 9, kFixed = 11;

// What a tile of the bags' rail grid lets a bag on it do.
enum class Rail : std::uint8_t { Free, Wall, AcrossOnly, AlongOnly, Stop, NotLeft };
inline constexpr std::uint8_t kRails = 6;

struct Veilstone {
	std::array<BagTile, kPushable> pushable{};
	std::array<BagTile, kFixed> fixed{};
	std::array<Rail, kGridSide * kGridSide> rails{};
};

// Overlay 8's tables (map-blocks.md, Kind 4): the bags' (x, z + 2) u32 pairs, and the rail grid.
inline constexpr rom::CodeTable kPushableTable{8, 0x0224C90C - 0x02249960};
inline constexpr rom::CodeTable kFixedTable{8, 0x0224C99C - 0x02249960};
inline constexpr rom::CodeTable kRailGrid{8, 0x0224E33C - 0x02249960};
inline constexpr std::size_t kBagBytes = 8;
inline constexpr std::uint32_t kBagTableZ = 2;  // the tables' z is the record's z + 2

// Refused: short tables, a bag off the grid, a rail value past 5.
[[nodiscard]] Result<Veilstone> parseVeilstone(std::span<const std::uint8_t> pushable,
												std::span<const std::uint8_t> fixed,
												std::span<const std::uint8_t> rails);
[[nodiscard]] Result<Veilstone> readVeilstone(const rom::Image &image);

// The tiles a bag on `from` slides when pushed `way`, with stacks standing on `stacks`: none when its rail tile keeps it
// from leaving that way; it goes on until the next tile is a wall, off the grid or a stack, and stops on a Stop tile.
[[nodiscard]] std::uint8_t slideLength(const Veilstone &gym, std::span<const BagTile> stacks, BagTile from, Facing way);

// A slide's frames, counted from the push's first frame with the player already facing the bag
// (tools/harness/map_block_bags.py): the bag's tile changes after kSlideBase + kSlideTile × tiles.
inline constexpr std::uint16_t kSlideBase = 61, kSlideTile = 16;
[[nodiscard]] constexpr std::uint16_t slideEnds(std::uint8_t tiles) {
	return static_cast<std::uint16_t>(kSlideBase + kSlideTile * tiles);
}

// The bags are objects of this id and look, facing up (tools/harness/map_block_bags.py: the 11 fixed ones, then the 9
// that move, on the tables' tiles). Their event indices are the engine's own, from kBagFirstIndex in that order.
inline constexpr std::uint16_t kBagId = 0xFD, kBagLook = 0x2000, kBagFirstIndex = 0x8000;

// The bags while kind 4 is set (`block`): placed as people at the player's height when the field has none, and taken
// away when it is not set.
void placeBags(const Veilstone &gym, FieldState &field, bool block);

// A push (map-blocks.md, Kind 4): the player stands still facing `way`, the way the pad is held, and a bag that moves
// is on the tile ahead; with 0 tiles to slide it only swings. None when there is no such bag.
[[nodiscard]] std::optional<BagSlide> bagPush(const Veilstone &gym, const FieldState &field, Facing way);

// The stacks standing: the fixed bags among the field's people, less the ones broken.
[[nodiscard]] bool isStack(const Person &person);

// The sounds of one frame of a push: the ones that start, and the one that stops.
struct BagSounds {
	std::vector<std::uint16_t> started;
	std::optional<std::uint16_t> stopped;
};

// A frame of `field.bagSlide`, holding the player: the bag is on its new tile from slideEnds(tiles), a stack on the
// tile past it is gone kStackGone frames later, and the push ends at pushEnds. At its end `field.bagSlide` is cleared.
BagSounds slideFrame(FieldState &field);

// The frame the bag's swing is over, and the one the push ends and the player is free.
[[nodiscard]] std::uint16_t swingEnds(const BagSlide &slide);
[[nodiscard]] std::uint16_t pushEnds(const BagSlide &slide);

// How the pushed bag is drawn: how far from its tile before the slide, in 1/0x10000 tiles, and the frame of its swing.
struct BagPose {
	std::int32_t moved = 0;
	std::uint16_t frame = 0;
};
[[nodiscard]] BagPose bagPose(const BagSlide &slide);
// How far the camera is from the player along the push, in 1/0x10000 tiles: it goes with a bag that slides far.
[[nodiscard]] std::int32_t bagCamera(const BagSlide &slide);
// The stack the pushed bag breaks and the frame of its breaking, from the frame it starts until the stack is gone.
struct BrokenStack {
	std::uint16_t person = 0, frame = 0;
};
[[nodiscard]] std::optional<BrokenStack> brokenStack(const FieldState &field);

// Kind 2, the Hearthome Gym's dark rooms (map-blocks.md, Kind 2): once the ordinary sight finds no one, a trainer
// (sight kind 1 or 2, not beaten) is seen when it stands 1 to kDarkRange tiles ahead of the player, the way the player
// faces, with nothing between; it looks back the other way. The first such person in order, if any.
inline constexpr std::uint8_t kDarkRange = 2;
[[nodiscard]] Result<std::optional<Seen>> darkSight(FieldWorld &world, const FieldState &state,
													const script::ScriptState &scripts);

}  // namespace pt::sim::map_block
