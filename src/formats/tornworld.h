#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "rom/rom.h"

// The Distortion World's field data (docs/re/distortion-world.md, The data files): fielddata/tornworld/tw_arc.narc,
// whose member 0 places each zone in one shared space and whose other members hold a zone's regions, plane
// transitions and camera areas; and fielddata/tornworld/tw_arc_attr.narc, the regions' tile grids.
namespace pt::formats::tornworld {

using rom::Bytes;
using rom::Result;

// A tile in the shared space: x and z across, y the height in tiles.
struct Tile {
	std::int16_t x = 0, y = 0, z = 0;
	bool operator==(const Tile &) const = default;
};

// Member 0's row for a zone: the member that holds its data, and its origin.
struct ZoneRow {
	std::uint32_t zone = 0;
	std::uint16_t member = 0;  // of tw_arc.narc, 1 on
	Tile origin;
};

// The face a region lies on, and so the player's plane there.
enum class Face : std::int16_t { Floor = 0, WallA = 1, WallB = 2, Ceiling = 3 };
inline constexpr std::int16_t kFaceCount = 4;

// A box in which the walk reads a grid of tw_arc_attr.narc in place of the map; both ends of each axis included.
struct Region {
	Face face = Face::Floor;
	std::uint16_t grid = 0;  // member of tw_arc_attr.narc
	Tile from, size;
	std::uint16_t width = 0, height = 0;  // of the grid, in cells
};

// A tile where pressing `key` moves the player onto another plane.
struct Transition {
	std::uint16_t kind = 0;  // 0 in every record of the ROM; the only kind the game has
	std::int16_t key = 0;    // the direction pressed: 0 up, 1 down, 2 left, 3 right
	Tile at;
	Tile move;               // in tiles: -2 to 2 on each axis in the ROM
	std::int16_t turn = 0;   // degrees, for drawing
	std::int16_t frames = 0;
	std::int16_t facing = 0;  // the direction faced at the end
	std::int16_t face = 0;    // the new face: 0-3, or kNoFace for the normal map
	std::int16_t region = 0;  // the new region's index in Zone::regions, or -1 for none
};
inline constexpr std::int16_t kNoFace = 4;

// A box where a step in direction `key` turns the camera; drawing only.
struct CameraArea {
	Tile from, size;
	std::array<std::int16_t, 3> values{};  // +0x0C-+0x10, not read
	std::int16_t key = 0;
	std::int16_t frames = 0;
};

// A floating floor, or a tree or rock: drawn while its group is shown. Where the player may walk does not depend on it.
struct Floor {
	std::uint32_t group = 0;  // under kFloorGroups
	std::uint16_t kind = 0;   // its model, under kFloorKinds
	Tile at;
};
inline constexpr std::uint32_t kFloorGroups = 24;
inline constexpr std::uint16_t kFloorKinds = 25;

// A box where pressing `key` shows or hides a group; both ends of each axis included.
struct FloorArea {
	std::uint32_t group = 0;
	std::int16_t key = 0;  // the direction pressed, as Transition::key
	bool shows = false;
	Tile from, size;
};

struct Zone {
	std::vector<Region> regions;
	std::vector<Transition> transitions;
	std::vector<CameraArea> cameras;
	std::vector<Floor> floors;
	std::vector<FloorArea> floorAreas;
	std::uint32_t shownFloors = 0;  // bit n: group n is shown at first
};

inline constexpr std::size_t kGridSide = 32;
using Grid = std::array<std::uint16_t, kGridSide * kGridSide>;  // permission words, index u + 32 v

[[nodiscard]] Result<std::vector<ZoneRow>> readIndex(Bytes data);
[[nodiscard]] Result<Zone> readZone(Bytes data);
[[nodiscard]] Result<Grid> readGrid(Bytes data);

}  // namespace pt::formats::tornworld
