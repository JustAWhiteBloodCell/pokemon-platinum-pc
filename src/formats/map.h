#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "rom/rom.h"

// Map blocks, the grids that lay them out, and the area records that pick their building models (docs/re/maps.md).
// The block's own model is left as a byte range for the model reader.
namespace pt::formats {

using rom::Bytes;
using rom::Error;
using rom::Result;

using Fixed = std::int32_t;  // 20.12 fixed point, as the ROM stores positions

struct Placement {
	std::uint32_t model = 0;  // member of build_model.narc
	std::array<Fixed, 3> position{};  // x, y, z from the block's centre
	std::uint32_t flag = 0;  // 0 or 1; meaning unknown (maps.md)
};

struct Plate {
	std::uint16_t low = 0, high = 0;  // points: the low and high x-z corners
	std::uint16_t normal = 0, constant = 0;
};

struct Strip {
	Fixed value = 0;  // plates with z min <= value and z max > the previous strip's value
	std::uint16_t count = 0, first = 0;  // a run of the access list
};

struct HeightMap {
	std::vector<std::array<Fixed, 2>> points;  // x, z
	std::vector<std::array<Fixed, 3>> normals;
	std::vector<Fixed> constants;
	std::vector<Plate> plates;
	std::vector<Strip> strips;
	std::vector<std::uint16_t> access;  // plate indices
};

struct Block {
	static constexpr std::size_t side = 32;
	std::array<std::uint16_t, side * side> permissions{};  // row by row; bit 15 and the low byte (maps.md)
	std::vector<Placement> placements;
	std::size_t modelOffset = 0, modelSize = 0;  // the BMD0 section, within the block's bytes
	HeightMap heights;
};

// A member of land_data.narc. Placement models must be below `modelCount`.
Result<Block> readBlock(Bytes data, std::size_t modelCount);
Result<HeightMap> readHeights(Bytes data);

struct Grid {
	static constexpr std::uint16_t none = 0xFFFF;
	std::uint8_t width = 0, height = 0;
	std::vector<std::uint16_t> zones;  // per cell, row by row; empty if the grid has no zone plane
	std::vector<std::uint8_t> heights;  // per cell; empty if the grid has no height plane
	std::vector<std::uint16_t> blocks;  // per cell: a land_data.narc member, or `none`
};

// A member of map_matrix.narc. Cells must name blocks below `blockCount` and zones below `zoneCount`.
Result<Grid> readGrid(Bytes data, std::size_t blockCount, std::size_t zoneCount);

// The cells (row by row) that hold a block of `zone`, for a zone whose header names this grid.
std::vector<std::size_t> zoneCells(const Grid &grid, std::uint16_t zone);

struct Area {
	std::uint16_t buildings = 0;  // member of area_build.narc
	std::uint16_t textures = 0;  // member of map_tex_set.narc
	std::uint16_t unknown2 = 0;
	std::uint16_t lights = 0;  // member of arealight.narc (field-light.md)
};

Result<Area> readArea(Bytes data);
// A member of area_build.narc: build_model.narc members, each below `modelCount`.
Result<std::vector<std::uint16_t>> readBuildingList(Bytes data, std::size_t modelCount);

}  // namespace pt::formats
