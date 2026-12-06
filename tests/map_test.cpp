// Map blocks, grids, areas and building lists on synthetic data built here; and, when PT_ROM names the player's ROM,
// every one of them in it.

#include <cstdlib>

#include "formats/map.h"
#include "fs/tree.h"
#include "rom_fixture.h"

using namespace pt;
using test::Blob;

namespace {

constexpr std::size_t models = 10;
constexpr std::size_t zones = 593;

void appendFixed(Blob &b, std::int32_t v) { test::append32(b, static_cast<std::uint32_t>(v)); }

Blob placement(std::uint32_t model, std::int32_t x) {
	Blob b;
	test::append32(b, model);
	for (std::int32_t v : {x, 0x2000, -x})
		appendFixed(b, v);
	for (int k = 0; k < 3; ++k)
		test::append32(b, 0);
	for (int k = 0; k < 3; ++k)
		test::append32(b, 0x1000);
	test::append32(b, 1);
	test::append32(b, 0);
	return b;
}

// Two plates side by side in z (-16..0 and 0..16) under two strips. By the rule (z min <= v[k], z max > v[k-1]),
// the strip at 0 holds both plates and the strip at 16 only the second.
Blob heights() {
	Blob h = test::text("BDHC");
	for (std::uint32_t n : {4u, 1u, 1u, 2u, 2u, 3u})
		test::append16(h, n);
	for (std::int32_t v : {-0x10000, -0x10000, 0x10000, 0, -0x10000, 0, 0x10000, 0x10000})
		appendFixed(h, v);
	for (std::int32_t v : {0, 0x1000, 0, -0x2000})  // normal straight up; constant -2: height 2
		appendFixed(h, v);
	for (std::uint32_t v : {0u, 1u, 0u, 0u, 2u, 3u, 0u, 0u})
		test::append16(h, v);
	appendFixed(h, 0);
	test::append16(h, 2);
	test::append16(h, 0);
	appendFixed(h, 0x10000);
	test::append16(h, 1);
	test::append16(h, 2);
	for (std::uint32_t v : {0u, 1u, 1u})
		test::append16(h, v);
	return h;
}

Blob model() {
	Blob m = test::text("BMD0");
	test::append32(m, 0x0002FEFF);
	test::append32(m, 16);
	test::append32(m, 0);
	return m;
}

Blob buildBlock(const Blob &buildings, const Blob &bdhc) {
	Blob perm;
	for (std::uint32_t i = 0; i < 32 * 32; ++i)
		test::append16(perm, i % 3 == 0 ? 0x8000 : i % 3 == 1 ? 0x0015 : 0);
	Blob mdl = model();
	Blob block;
	for (const Blob *s : std::initializer_list<const Blob *>{&perm, &buildings, &mdl, &bdhc})
		test::append32(block, static_cast<std::uint32_t>(s->size()));
	for (const Blob *s : std::initializer_list<const Blob *>{&perm, &buildings, &mdl, &bdhc})
		block.insert(block.end(), s->begin(), s->end());
	return block;
}

Blob twoBuildings() {
	Blob b = placement(3, 0x8000);
	Blob c = placement(9, -0x8000);
	b.insert(b.end(), c.begin(), c.end());
	return b;
}

void block() {
	Blob data = buildBlock(twoBuildings(), heights());
	auto b = formats::readBlock(data, models);
	PT_CHECK(b.has_value());
	if (!b)
		return;
	PT_CHECK(b->permissions[0] == 0x8000 && b->permissions[1] == 0x15 && b->permissions[1023] == 0x8000);
	PT_CHECK(b->placements.size() == 2 && b->placements[1].model == 9 && b->placements[1].position[0] == -0x8000 &&
	         b->placements[1].position[2] == 0x8000 && b->placements[0].flag == 1);
	PT_CHECK(b->modelOffset == 16 + 0x800 + 96 && b->modelSize == 16 && data[b->modelOffset] == 'B');
	const auto &h = b->heights;
	PT_CHECK(h.points.size() == 4 && h.plates.size() == 2 && h.plates[1].low == 2 && h.constants[0] == -0x2000);
	PT_CHECK(h.strips.size() == 2 && h.strips[1].first == 2 && (h.access == std::vector<std::uint16_t>{0, 1, 1}));

	// Two stray bytes after the whole records, as one block of the ROM has.
	Blob stray = twoBuildings();
	stray.insert(stray.end(), {0x0D, 0x0A});
	auto s = formats::readBlock(buildBlock(stray, heights()), models);
	PT_CHECK(s && s->placements.size() == 2);
}

void refusesTruncated() {
	Blob data = buildBlock(twoBuildings(), heights());
	for (std::size_t n = 0; n < data.size(); ++n)
		PT_CHECK(!formats::readBlock(Blob(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(n)), models));
	Blob h = heights();
	for (std::size_t n = 0; n < h.size(); ++n)
		PT_CHECK(!formats::readHeights(Blob(h.begin(), h.begin() + static_cast<std::ptrdiff_t>(n))));
}

void refusesCorrupt() {
	auto refusedBlock = [](const Blob &buildings, const Blob &bdhc) {
		return !formats::readBlock(buildBlock(buildings, bdhc), models).has_value();
	};
	const Blob good = twoBuildings();
	const Blob h = heights();
	PT_CHECK(!refusedBlock(good, h));
	PT_CHECK(refusedBlock(placement(models, 0), h));  // model past the list
	Blob rotated = good;
	test::put32(rotated, 20, 0x4000);
	PT_CHECK(refusedBlock(rotated, h));
	Blob scaled = good;
	test::put32(scaled, 32, 0x2000);
	PT_CHECK(refusedBlock(scaled, h));
	Blob flagged = good;
	test::put32(flagged, 40, 2);
	PT_CHECK(refusedBlock(flagged, h));

	Blob data = buildBlock(good, h);
	Blob perm = data;
	test::put16(perm, 16, 0x0100);  // a permission bit the spec does not know
	PT_CHECK(!formats::readBlock(perm, models));
	Blob sizes = data;
	test::put32(sizes, 0, 0x7FF);  // sections no longer fill the block
	PT_CHECK(!formats::readBlock(sizes, models));
	Blob huge = data;
	test::put32(huge, 4, 0xFFFFFFF0);
	PT_CHECK(!formats::readBlock(huge, models));
	Blob bmd = data;
	bmd[16 + 0x800 + 96] = 'X';
	PT_CHECK(!formats::readBlock(bmd, models));
	Blob bmdSize = data;
	test::put32(bmdSize, 16 + 0x800 + 96 + 8, 17);
	PT_CHECK(!formats::readBlock(bmdSize, models));

	auto refusedHeights = [&](std::size_t at, std::uint32_t value, bool wide) {
		Blob c = h;
		wide ? test::put32(c, at, value) : test::put16(c, at, value);
		return !formats::readHeights(c).has_value();
	};
	PT_CHECK(refusedHeights(0, 0x58484442, true));  // magic
	PT_CHECK(refusedHeights(4, 5, false));  // a count that no longer fills the section
	constexpr std::size_t plates = 16 + 32 + 12 + 4, strips = plates + 16, access = strips + 16;
	PT_CHECK(refusedHeights(plates, 4, false));  // point past the table
	PT_CHECK(refusedHeights(plates + 4, 1, false));  // normal past the table
	PT_CHECK(refusedHeights(plates + 6, 1, false));  // constant past the table
	PT_CHECK(!refusedHeights(plates + 8, 3, false));  // corners p3 and p3: an empty plate is still well formed
	PT_CHECK(refusedHeights(plates, 3, false));  // low corner p3 above the high corner p1
	PT_CHECK(refusedHeights(strips + 8, 0, true));  // second value not above the first
	PT_CHECK(refusedHeights(strips + 14, 1, false));  // second run does not follow the first
	PT_CHECK(refusedHeights(strips + 12, 2, false));  // runs do not cover the access list
	PT_CHECK(refusedHeights(access, 2, false));  // access entry past the plates
}

Blob buildGrid(bool withZones, bool withHeights) {
	Blob g{3, 2, static_cast<std::uint8_t>(withZones), static_cast<std::uint8_t>(withHeights), 2, 'a', 'b'};
	if (withZones)
		for (std::uint32_t z : {7u, 7u, 8u, 7u, 8u, 8u})
			test::append16(g, z);
	if (withHeights)
		g.insert(g.end(), {0, 2, 4, 0, 2, 4});
	for (std::uint32_t b : {0u, 1u, 0xFFFFu, 2u, 3u, 4u})
		test::append16(g, b);
	return g;
}

void grid() {
	auto plain = formats::readGrid(buildGrid(false, false), 5, zones);
	PT_CHECK(plain && plain->width == 3 && plain->height == 2 && plain->zones.empty() && plain->heights.empty());
	PT_CHECK(plain && (formats::zoneCells(*plain, 99) == std::vector<std::size_t>{0, 1, 3, 4, 5}));
	auto full = formats::readGrid(buildGrid(true, true), 5, zones);
	PT_CHECK(full && full->heights[2] == 4 && full->blocks[2] == formats::Grid::none);
	PT_CHECK(full && (formats::zoneCells(*full, 7) == std::vector<std::size_t>{0, 1, 3}));
	PT_CHECK(full && (formats::zoneCells(*full, 8) == std::vector<std::size_t>{4, 5}));  // cell 2 holds no block
	for (bool z : {false, true}) {
		Blob data = buildGrid(z, true);
		for (std::size_t n = 0; n < data.size(); ++n)
			PT_CHECK(!formats::readGrid(Blob(data.begin(), data.begin() + static_cast<std::ptrdiff_t>(n)), 5, zones));
		Blob longer = data;
		longer.push_back(0);
		PT_CHECK(!formats::readGrid(longer, 5, zones));
	}
	PT_CHECK(!formats::readGrid(buildGrid(false, false), 4, zones));  // block 4 past the blocks
	PT_CHECK(!formats::readGrid(buildGrid(true, false), 5, 8));  // zone 8 past the zones
	Blob flag = buildGrid(false, false);
	flag[2] = 2;
	PT_CHECK(!formats::readGrid(flag, 5, zones));
	PT_CHECK(!formats::readGrid(Blob{0, 4, 0, 0, 0}, 5, zones));  // no cells
}

void areas() {
	auto a = formats::readArea(Blob{3, 0, 4, 0, 5, 0, 1, 0});
	PT_CHECK(a && a->buildings == 3 && a->textures == 4 && a->unknown2 == 5 && a->unknown3 == 1);
	PT_CHECK(!formats::readArea(Blob{3, 0, 4, 0, 5, 0, 1}));
	Blob list;
	for (std::uint32_t v : {2u, 4u, 9u})
		test::append16(list, v);
	auto l = formats::readBuildingList(list, models);
	PT_CHECK(l && (*l == std::vector<std::uint16_t>{4, 9}));
	for (std::size_t n = 0; n < list.size(); ++n)
		PT_CHECK(!formats::readBuildingList(Blob(list.begin(), list.begin() + static_cast<std::ptrdiff_t>(n)), models));
	PT_CHECK(!formats::readBuildingList(list, 9));
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("map_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	fs::Tree tree(*image);
	auto blocks = tree.archive("fielddata/land_data/land_data.narc");
	auto grids = tree.archive("fielddata/mapmatrix/map_matrix.narc");
	auto areaData = tree.archive("fielddata/areadata/area_data.narc");
	auto lists = tree.archive("fielddata/areadata/area_build_model/area_build.narc");
	auto buildings = tree.archive("fielddata/build_model/build_model.narc");
	PT_CHECK(blocks && grids && areaData && lists && buildings);
	if (!blocks || !grids || !areaData || !lists || !buildings)
		return;
	std::size_t placements = 0, plates = 0, cells = 0, read = 0;
	auto report = [](const char *what, std::size_t i, const rom::Error &e) {
		std::fprintf(stderr, "%s %zu: %s\n", what, i, e.message.c_str());
	};
	for (std::size_t i = 0; i < blocks->size(); ++i) {
		auto b = formats::readBlock(*blocks->member(i), buildings->size());
		PT_CHECK(b.has_value());
		if (!b) {
			report("block", i, b.error());
			continue;
		}
		++read;
		placements += b->placements.size();
		plates += b->heights.plates.size();
	}
	for (std::size_t i = 0; i < grids->size(); ++i) {
		auto g = formats::readGrid(*grids->member(i), blocks->size(), zones);
		PT_CHECK(g.has_value());
		if (!g) {
			report("grid", i, g.error());
			continue;
		}
		++read;
		cells += g->blocks.size();
	}
	for (std::size_t i = 0; i < areaData->size(); ++i) {
		auto a = formats::readArea(*areaData->member(i));
		PT_CHECK(a && a->buildings < lists->size());
		read += a.has_value();
	}
	for (std::size_t i = 0; i < lists->size(); ++i) {
		auto l = formats::readBuildingList(*lists->member(i), buildings->size());
		PT_CHECK(l.has_value());
		read += l.has_value();
	}
	PT_CHECK(read == 666 + 289 + 75 + 71 && placements == 3476 && plates == 8974);
	std::printf("map_test: player's ROM: %zu members read, %zu placements, %zu plates, %zu grid cells\n", read,
	            placements, plates, cells);
}

}  // namespace

int main() {
	block();
	refusesTruncated();
	refusesCorrupt();
	grid();
	areas();
	playersRom();
	return test::finish("map_test");
}
