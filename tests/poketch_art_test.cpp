// The Pokétch's pictures read from a synthetic graphic/poketch.narc built here: good input, and corrupt and short
// members, each refused with an error. With PT_ROM set, the player's archive reads; tools/re/check_poketch.py checks it.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <span>
#include <string>
#include <vector>

#include "apps/poketch_art.h"
#include "apps/poketch_places.h"
#include "rom/rom.h"
#include "rom_fixture.h"

using namespace pt;
using test::Blob;

namespace {

constexpr std::size_t kMembers = 121, kColors = 0, kMapScreen = 115, kMapTiles = 117, kMarkCells = 118,
					  kMarkTiles = 120;

struct Chunk {
	std::string tag;
	Blob data;
};

// A 2D file: the common header and its chunks, sizes filled in.
Blob file(const std::string &tag, const std::vector<Chunk> &chunks) {
	Blob b = test::text(tag);
	test::append16(b, 0xFEFF);
	test::append16(b, 0x0100);
	test::append32(b, 0);
	test::append16(b, 16);
	test::append16(b, static_cast<std::uint32_t>(chunks.size()));
	for (const Chunk &c : chunks) {
		const Blob t = test::text(c.tag);
		b.insert(b.end(), t.begin(), t.end());
		test::append32(b, static_cast<std::uint32_t>(c.data.size() + 8));
		b.insert(b.end(), c.data.begin(), c.data.end());
	}
	test::put32(b, 8, static_cast<std::uint32_t>(b.size()));
	return b;
}

// `rows` rows of 16 4-bit colours, colour i being i.
Blob palettes(std::size_t rows) {
	Blob d;
	test::append16(d, 3);
	test::append16(d, 0);
	test::append32(d, 0);
	test::append32(d, static_cast<std::uint32_t>(rows * 32));
	test::append32(d, 16);
	for (std::size_t i = 0; i < rows * 16; ++i)
		test::append16(d, static_cast<std::uint32_t>(i));
	return file("RLCN", {{"TTLP", d}});
}

// `count` 4-bit tiles in a row, tile t all colour index t + 1.
Blob tiles(std::uint16_t count) {
	Blob d;
	test::append16(d, 1);
	test::append16(d, count);
	test::append32(d, 3);
	test::append32(d, 0);
	test::append32(d, 0);
	test::append32(d, std::uint32_t{count} * 32);
	test::append32(d, 24);
	for (std::uint16_t t = 0; t < count; ++t)
		d.insert(d.end(), 32, static_cast<std::uint8_t>((t + 1) | (t + 1) << 4));
	return file("RGCN", {{"RAHC", d}});
}

Blob screen(std::uint16_t width, std::uint16_t height, const std::function<std::uint16_t(std::size_t)> &entry) {
	const std::size_t count = std::size_t{width / 8u} * (height / 8u);
	Blob d;
	test::append16(d, width);
	test::append16(d, height);
	test::append32(d, 0);
	test::append32(d, static_cast<std::uint32_t>(count * 2));
	for (std::size_t i = 0; i < count; ++i)
		test::append16(d, entry(i));
	return file("RCSN", {{"NRCS", d}});
}

// One cell of one 8 x 8 OAM entry, with its label and the closing chunk.
Blob cells() {
	Blob d;
	test::append16(d, 1);
	test::append16(d, 0);
	test::append32(d, 24);
	for (int k = 0; k < 4; ++k)
		test::append32(d, 0);
	test::append16(d, 1);
	test::append16(d, 0);
	test::append32(d, 0);
	test::append16(d, 0);
	test::append16(d, 0);
	test::append16(d, 0);
	Blob labels, end;
	test::append32(labels, 0);
	labels.insert(labels.end(), {'a', 0, 0, 0});
	test::append32(end, 0);
	return file("RECN", {{"KBEC", d}, {"LBAL", labels}, {"TXEU", end}});
}

// Tile i % 4 for entry i, entry 1 flipped in x.
std::uint16_t mapEntry(std::size_t i) {
	constexpr std::uint16_t kFlipX = 1u << 10;
	return static_cast<std::uint16_t>(i % 4 | (i == 1 ? kFlipX : 0));
}

std::vector<Blob> goodMembers() {
	std::vector<Blob> m(kMembers);
	m[kColors] = palettes(16);
	m[kMapScreen] = test::lz10Literals(screen(256, 192, mapEntry));
	m[kMapTiles] = tiles(4);
	m[kMarkCells] = cells();
	m[kMarkTiles] = tiles(1);
	return m;
}

rom::Result<apps::PoketchArt> read(const std::vector<Blob> &members) {
	test::Dir root;
	root.dirs["graphic"].files["poketch.narc"] = test::buildArchive(members);
	auto image = rom::Image::fromBytes(test::buildRom(root, {Blob(32, 0)}).image);
	PT_CHECK(image.has_value());
	if (!image)
		return std::unexpected(rom::Error{"no image"});
	return apps::readPoketchArt(fs::Tree(*image));
}

void good() {
	auto art = read(goodMembers());
	PT_CHECK(art.has_value());
	if (!art) {
		std::printf("%s\n", art.error().message.c_str());
		return;
	}
	PT_CHECK(art->colorSets[0][0] == 0 && art->colorSets[1][0] == 32 && art->colorSets[7][31] == 255);
	PT_CHECK(apps::mapIndex(*art, 0, 0) == 1 && apps::mapIndex(*art, 8, 0) == 2 && apps::mapIndex(*art, 31, 0) == 4);
	PT_CHECK(apps::mapIndex(*art, apps::kMapWidth, 0) == 0 && apps::mapIndex(*art, 0, apps::kMapHeight) == 0);
	PT_CHECK(art->markCells.cells.size() == 1 && art->markTiles.count() == 1);
}

// Each refused: too few colours, a tile past the map's, a screen of the wrong size, a cut member, too few members.
void refused() {
	const std::vector<std::function<void(std::vector<Blob> &)>> breaks{
		[](std::vector<Blob> &m) { m[kColors] = palettes(15); },
		[](std::vector<Blob> &m) { m[kMapScreen] = screen(256, 192, [](std::size_t i) { return i == 700 ? 4 : 0; }); },
		[](std::vector<Blob> &m) { m[kMapScreen] = screen(128, 192, mapEntry); },
		[](std::vector<Blob> &m) { m[kMapTiles].resize(m[kMapTiles].size() / 2); },
		[](std::vector<Blob> &m) { m[kColors].resize(20); },
		[](std::vector<Blob> &m) { m[kMarkCells] = Blob{}; },
		[](std::vector<Blob> &m) { m.resize(kMarkTiles); },
	};
	for (const auto &brk : breaks) {
		std::vector<Blob> m = goodMembers();
		brk(m);
		const auto art = read(m);
		PT_CHECK(!art.has_value() && art.error().message.find("poketch.narc") != std::string::npos);
	}
}

// With PT_ROM set, the player's own archive reads.
void playerRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("poketch_art_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	const auto art = apps::readPoketchArt(fs::Tree(*image));
	PT_CHECK(art.has_value());
	const auto places = apps::readMapPlaces(*image);
	PT_CHECK(places.has_value());
	if (places) {  // a block further right or down is no further left or up on the map
		PT_CHECK(std::ranges::is_sorted(places->columns) && std::ranges::is_sorted(places->rows));
	}
}

// Overlay 25's tables (poketch_places.h): read from a synthetic overlay; a short one and a place off the screen are
// refused.
void places() {
	std::vector<std::uint8_t> overlay(0x24C2, 0);
	const auto put16 = [&](std::size_t at, std::uint16_t v) {
		overlay[at] = static_cast<std::uint8_t>(v);
		overlay[at + 1] = static_cast<std::uint8_t>(v >> 8);
	};
	put16(0x23D0 + 2 * 3, 44);          // column 3
	put16(0x240C + 2 * 27, 156);        // row 27
	put16(0x244E + 4 * 2, 600);         // roamer place 2: zone 600 at (47, 150)
	overlay[0x244E + 4 * 2 + 2] = 47;
	overlay[0x244E + 4 * 2 + 3] = 150;
	overlay[0x23B0 + 8 * 1] = 50;       // fixed marker 1 at (50, 42)
	overlay[0x23B0 + 8 * 1 + 4] = 42;
	const auto read = apps::parseMapPlaces(overlay);
	PT_CHECK(read.has_value());
	if (read) {
		PT_CHECK(read->columns[3] == 44 && read->rows[27] == 156);
		PT_CHECK(read->roamers[2].zone == 600 && read->roamers[2].at == (std::array<std::uint8_t, 2>{47, 150}));
		PT_CHECK(read->markers[1] == (std::array<std::uint8_t, 2>{50, 42}));
	}
	PT_CHECK(!apps::parseMapPlaces(std::span(overlay).first(overlay.size() - 1)));
	std::vector<std::uint8_t> off = overlay;
	off[0x240C] = 0xC0;  // row 0 at y 192
	PT_CHECK(!apps::parseMapPlaces(off));
	off = overlay;
	off[0x23B0 + 4] = 200;  // marker 0 at y 200
	PT_CHECK(!apps::parseMapPlaces(off));
}

}  // namespace

int main() {
	good();
	refused();
	playerRom();
	places();
	return test::finish("poketch_art_test");
}
