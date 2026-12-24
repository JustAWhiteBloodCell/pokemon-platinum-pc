// The Distortion World's tw_arc and tw_arc_attr members on synthetic data built here; and, when PT_ROM names the
// player's ROM, every member of both (docs/re/distortion-world.md, The data files).

#include <cstdlib>

#include "formats/tornworld.h"
#include "fs/tree.h"
#include "rom/rom.h"
#include "rom_fixture.h"

using namespace pt;
using namespace pt::formats::tornworld;
using test::Blob;

namespace {

void append16s(Blob &b, std::initializer_list<int> values) {
	for (const int v : values) {
		test::append16(b, static_cast<std::uint16_t>(v));
	}
}

Blob index() {
	Blob b;
	test::append32(b, 2);
	test::append32(b, 573);
	append16s(b, {0, 21, 288, 10});
	test::append32(b, 582);
	append16s(b, {8, 0, 0, 0});
	return b;
}

// One region (a wall), one transition onto it, no camera area, one floor and one area that hides it.
Blob zone() {
	Blob regions, transitions, objects;
	test::append32(regions, 1);
	append16s(regions, {1, 2, 11, 258, 48, 0, 3, 9, 32, 32});
	test::append32(transitions, 1);
	append16s(transitions, {0, 2, 0, 0, 12, 257, 49, 0, 0, 0, -1, 1, -1, 90, 16, 1, 0, 2, 1, 0});
	for (const std::uint32_t word : {1U, 1U, 6U, 2U}) {  // a floor, an area, groups 1 and 2 shown; the floor's group
		test::append32(objects, word);
	}
	append16s(objects, {1, 15, 1, 20});
	test::append32(objects, 2);
	append16s(objects, {3, 0, 14, 1, 19, 2, 0, 1});
	Blob b;
	test::append32(b, 0);
	test::append32(b, static_cast<std::uint32_t>(regions.size()));
	test::append32(b, static_cast<std::uint32_t>(transitions.size()));
	test::append32(b, 0);
	test::append32(b, static_cast<std::uint32_t>(objects.size()));
	for (const Blob *s : {&regions, &transitions, &objects}) {
		b.insert(b.end(), s->begin(), s->end());
	}
	return b;
}

void reads() {
	const Blob i = index();
	auto rows = readIndex(i);
	PT_CHECK(rows && rows->size() == 2 && (*rows)[0].zone == 573 && (*rows)[0].member == 1 &&
			 (*rows)[0].origin == (Tile{21, 288, 10}) && (*rows)[1].member == 9);
	const Blob z = zone();
	auto read = readZone(z);
	PT_CHECK(read && read->regions.size() == 1 && read->transitions.size() == 1 && read->cameras.empty());
	if (read) {
		const Region &g = read->regions[0];
		PT_CHECK(g.face == Face::WallA && g.grid == 2 && g.from == (Tile{11, 258, 48}) && g.size == (Tile{0, 3, 9}));
		const Transition &t = read->transitions[0];
		PT_CHECK(t.key == 2 && t.at == (Tile{12, 257, 49}) && t.move == (Tile{-1, 1, -1}) && t.turn == 90 &&
				 t.frames == 16 && t.facing == 2 && t.face == 1 && t.region == 0);
		PT_CHECK(read->shownFloors == 6 && read->floors.size() == 1 && read->floorAreas.size() == 1);
		const Floor &floor = read->floors.at(0);
		PT_CHECK(floor.group == 2 && floor.kind == 1 && floor.at == (Tile{15, 1, 20}));
		const FloorArea &area = read->floorAreas.at(0);
		PT_CHECK(area.group == 2 && area.key == 3 && !area.shows && area.from == (Tile{14, 1, 19}) &&
				 area.size == (Tile{2, 0, 1}));
	}
	Blob grid(2048, 0);
	grid[2 * 33] = 0x5A;
	grid[2 * 33 + 1] = 0x80;
	auto g = readGrid(grid);
	PT_CHECK(g && (*g)[33] == 0x805A && (*g)[0] == 0);
}

void refuses() {
	PT_CHECK(!readIndex(Blob{}));
	Blob i = index();
	i.pop_back();
	PT_CHECK(!readIndex(i));
	Blob big = index();
	big[0] = 0xFF;
	PT_CHECK(!readIndex(big));
	const Blob z = zone();
	for (std::size_t cut = 0; cut < z.size(); ++cut) {
		PT_CHECK(!readZone(Blob(z.begin(), z.begin() + static_cast<std::ptrdiff_t>(cut))));
	}
	Blob extra = z;
	extra.push_back(0);
	PT_CHECK(!readZone(extra));
	Blob count = z;
	count[0x14] = 2;  // two regions in a section of one
	PT_CHECK(!readZone(count));
	Blob face = z;
	face[0x18] = 7;  // a region of face 7
	PT_CHECK(!readZone(face));
	Blob region = z;
	region[0x14 + 24 + 4 + 0x26] = 3;  // a transition to region 3 of one
	PT_CHECK(!readZone(region));
	constexpr std::size_t kObjects = 44, kFloorSize = 12, kAreaSize = 20;
	const std::size_t header = z.size() - kObjects, floor = header + kFloorSize, area = z.size() - kAreaSize;
	for (const auto &[at, value] : {std::pair{header, 2}, {header + 4, 0}, {header + 7, 0x80}, {floor, 24},
									{floor + 4, 25}, {area, 24}, {area + 4, 4}, {area + 15, 0x80}}) {
		Blob bad = z;  // counts past the section, or a group, kind, key or box that there is not
		bad[at] = static_cast<std::uint8_t>(value);
		PT_CHECK(!readZone(bad));
	}
	PT_CHECK(!readGrid(Blob(2047, 0)));
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("tornworld_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	fs::Tree tree(*image);
	auto arc = tree.archive("fielddata/tornworld/tw_arc.narc");
	auto attr = tree.archive("fielddata/tornworld/tw_arc_attr.narc");
	PT_CHECK(arc && attr);
	if (!arc || !attr) {
		return;
	}
	auto rows = readIndex(*arc->member(0));
	PT_CHECK(rows && rows->size() == 10);
	std::size_t regions = 0, transitions = 0, floors = 0, areas = 0;
	for (std::size_t m = 1; m < arc->size(); ++m) {
		auto z = readZone(*arc->member(m));
		PT_CHECK(z.has_value());
		if (!z) {
			continue;
		}
		regions += z->regions.size();
		transitions += z->transitions.size();
		floors += z->floors.size();
		areas += z->floorAreas.size();
		for (const Region &g : z->regions) {
			PT_CHECK(g.grid < attr->size());
		}
	}
	for (std::size_t m = 0; m < attr->size(); ++m) {
		PT_CHECK(readGrid(*attr->member(m)).has_value());
	}
	PT_CHECK(arc->size() == 11 && regions == 10 && transitions == 20 && floors == 212 && areas == 144);
	std::printf("tornworld_test: player's ROM: %zu zones, %zu regions, %zu transitions\n", rows ? rows->size() : 0,
				regions, transitions);
}

}  // namespace

int main() {
	reads();
	refuses();
	playersRom();
	return test::finish("tornworld_test");
}
