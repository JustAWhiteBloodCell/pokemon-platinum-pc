#include "formats/map.h"

#include <format>

namespace pt::formats {
namespace {

using rom::fits;
using rom::le16;
using rom::le32;

constexpr std::size_t headerSize = 16;
constexpr std::size_t placementSize = 48;
constexpr std::uint32_t one = 0x1000;

std::unexpected<Error> fail(std::string message) { return std::unexpected(Error{std::move(message)}); }

Fixed fixed(Bytes data, std::size_t offset) { return static_cast<Fixed>(le32(data, offset)); }

Result<std::vector<Placement>> readPlacements(Bytes data, std::size_t modelCount) {
	std::vector<Placement> out;
	// One block in the ROM has a section two bytes longer than its records (maps.md); a shorter remainder is ignored.
	for (std::size_t at = 0; at + placementSize <= data.size(); at += placementSize) {
		Placement p;
		p.model = le32(data, at);
		for (std::size_t k = 0; k < 3; ++k)
			p.position[k] = fixed(data, at + 4 + 4 * k);
		if (p.model >= modelCount)
			return fail(std::format("map: placement of model {}, past the {} building models", p.model, modelCount));
		for (std::size_t k = 0; k < 3; ++k) {
			if (le32(data, at + 16 + 4 * k) != 0)
				return fail("map: rotated buildings are not supported (no block in the ROM has one)");
			if (le32(data, at + 28 + 4 * k) != one)
				return fail("map: scaled buildings are not supported (no block in the ROM has one)");
		}
		p.flag = le32(data, at + 40);
		if (p.flag > 1 || le32(data, at + 44) != 0)
			return fail("map: placement words 40-47 outside the values the ROM uses");
		out.push_back(p);
	}
	return out;
}

}  // namespace

Result<HeightMap> readHeights(Bytes data) {
	if (!fits(data, 0, headerSize) || data[0] != 'B' || data[1] != 'D' || data[2] != 'H' || data[3] != 'C')
		return fail("heights: no BDHC header");
	std::array<std::size_t, 6> count{};
	for (std::size_t k = 0; k < 6; ++k)
		count[k] = le16(data, 4 + 2 * k);
	constexpr std::array<std::size_t, 6> size{8, 12, 4, 8, 8, 2};
	std::size_t total = headerSize;
	for (std::size_t k = 0; k < 6; ++k)
		total += count[k] * size[k];
	if (total != data.size())
		return fail("heights: counts do not fill the section");
	HeightMap h;
	std::size_t at = headerSize;
	for (std::size_t i = 0; i < count[0]; ++i, at += 8)
		h.points.push_back({fixed(data, at), fixed(data, at + 4)});
	for (std::size_t i = 0; i < count[1]; ++i, at += 12)
		h.normals.push_back({fixed(data, at), fixed(data, at + 4), fixed(data, at + 8)});
	for (std::size_t i = 0; i < count[2]; ++i, at += 4)
		h.constants.push_back(fixed(data, at));
	for (std::size_t i = 0; i < count[3]; ++i, at += 8) {
		Plate p{le16(data, at), le16(data, at + 2), le16(data, at + 4), le16(data, at + 6)};
		if (p.low >= count[0] || p.high >= count[0] || p.normal >= count[1] || p.constant >= count[2])
			return fail(std::format("heights: plate {} refers past its tables", i));
		if (h.points[p.low][0] > h.points[p.high][0] || h.points[p.low][1] > h.points[p.high][1])
			return fail(std::format("heights: plate {} has its corners the wrong way round", i));
		h.plates.push_back(p);
	}
	std::size_t next = 0;
	for (std::size_t i = 0; i < count[4]; ++i, at += 8) {
		Strip s{fixed(data, at), le16(data, at + 4), le16(data, at + 6)};
		if (s.first != next || (i > 0 && s.value <= h.strips.back().value))
			return fail(std::format("heights: strip {} out of order", i));
		next += s.count;
		h.strips.push_back(s);
	}
	if (next != count[5])
		return fail("heights: strips do not cover the access list");
	for (std::size_t i = 0; i < count[5]; ++i, at += 2) {
		std::uint16_t plate = le16(data, at);
		if (plate >= count[3])
			return fail(std::format("heights: access entry {} names no plate", i));
		h.access.push_back(plate);
	}
	return h;
}

Result<Block> readBlock(Bytes data, std::size_t modelCount) {
	if (!fits(data, 0, headerSize))
		return fail("map: block shorter than its header");
	std::array<std::size_t, 4> size{};
	std::size_t total = headerSize;
	for (std::size_t k = 0; k < 4; ++k) {
		size[k] = le32(data, 4 * k);
		if (size[k] > data.size())
			return fail("map: a block section larger than the block");
		total += size[k];
	}
	if (total != data.size())
		return fail("map: block sections do not fill the block");
	if (size[0] != 2 * Block::side * Block::side)
		return fail("map: permissions are not 32 x 32 words");
	Block block;
	for (std::size_t i = 0; i < block.permissions.size(); ++i) {
		block.permissions[i] = le16(data, headerSize + 2 * i);
		if ((block.permissions[i] & 0x7F00) != 0)
			return fail(std::format("map: permission word {:#06x} uses bits 8-14, unknown", block.permissions[i]));
	}
	std::size_t at = headerSize + size[0];
	auto placements = readPlacements(data.subspan(at, size[1]), modelCount);
	if (!placements)
		return std::unexpected(placements.error());
	block.placements = std::move(*placements);
	at += size[1];
	Bytes model = data.subspan(at, size[2]);
	if (model.size() < 12 || model[0] != 'B' || model[1] != 'M' || model[2] != 'D' || model[3] != '0' ||
	    le32(model, 8) != model.size())
		return fail("map: the model section is not one BMD0 file");
	block.modelOffset = at;
	block.modelSize = size[2];
	at += size[2];
	auto heights = readHeights(data.subspan(at, size[3]));
	if (!heights)
		return std::unexpected(heights.error());
	block.heights = std::move(*heights);
	return block;
}

Result<Grid> readGrid(Bytes data, std::size_t blockCount, std::size_t zoneCount) {
	if (!fits(data, 0, 5))
		return fail("grid: shorter than its header");
	Grid g;
	g.width = data[0];
	g.height = data[1];
	std::size_t hasZones = data[2], hasHeights = data[3], at = 5 + std::size_t{data[4]};
	std::size_t cells = std::size_t{g.width} * g.height;
	if (cells == 0 || hasZones > 1 || hasHeights > 1)
		return fail("grid: empty, or a plane flag other than 0 and 1");
	if (at + cells * (2 * hasZones + hasHeights + 2) != data.size())
		return fail("grid: its planes do not fill it");
	for (std::size_t i = 0; i < cells * hasZones; ++i, at += 2) {
		g.zones.push_back(le16(data, at));
		if (g.zones.back() >= zoneCount)
			return fail(std::format("grid: cell {} names zone {}, past the {} zones", i, g.zones.back(), zoneCount));
	}
	for (std::size_t i = 0; i < cells * hasHeights; ++i, ++at)
		g.heights.push_back(data[at]);
	for (std::size_t i = 0; i < cells; ++i, at += 2) {
		g.blocks.push_back(le16(data, at));
		if (g.blocks.back() != Grid::none && g.blocks.back() >= blockCount)
			return fail(std::format("grid: cell {} names block {}, past the {} blocks", i, g.blocks.back(), blockCount));
	}
	return g;
}

std::vector<std::size_t> zoneCells(const Grid &grid, std::uint16_t zone) {
	std::vector<std::size_t> cells;
	for (std::size_t i = 0; i < grid.blocks.size(); ++i)
		if (grid.blocks[i] != Grid::none && (grid.zones.empty() || grid.zones[i] == zone))
			cells.push_back(i);
	return cells;
}

Result<Area> readArea(Bytes data) {
	if (data.size() != 8)
		return fail("area: not 8 bytes");
	return Area{le16(data, 0), le16(data, 2), le16(data, 4), le16(data, 6)};
}

Result<std::vector<std::uint16_t>> readBuildingList(Bytes data, std::size_t modelCount) {
	if (!fits(data, 0, 2) || data.size() != 2 + 2 * std::size_t{le16(data, 0)})
		return fail("building list: its count does not fill it");
	std::vector<std::uint16_t> out;
	for (std::size_t at = 2; at < data.size(); at += 2) {
		out.push_back(le16(data, at));
		if (out.back() >= modelCount)
			return fail(std::format("building list: model {}, past the {} building models", out.back(), modelCount));
	}
	return out;
}

}  // namespace pt::formats
