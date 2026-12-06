// The 2D formats and their conversion on synthetic files built here: every reader on good, truncated and corrupt input,
// the sprite unscrambling, screens' block order and cells drawn from their OAM. With PT_ROM set, every 2D file of the
// player's ROM is read.

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <tuple>
#include <string>
#include <vector>

#include "convert/g2d.h"
#include "fs/archive.h"
#include "rom/rom.h"
#include "rom_fixture.h"

using namespace pt;
using test::Blob;
namespace g2d = formats::g2d;

namespace {

struct Chunk {
	std::string tag;
	Blob data;
};

// A 2D file: the common header and chunks, sizes filled in.
Blob file(const std::string &tag, const std::vector<Chunk> &chunks, std::uint32_t version = 0x0100) {
	Blob b = test::text(tag);
	test::append16(b, 0xFEFF);
	test::append16(b, version);
	test::append32(b, 0);
	test::append16(b, 16);
	test::append16(b, static_cast<std::uint32_t>(chunks.size()));
	for (const Chunk &c : chunks) {
		Blob t = test::text(c.tag);
		b.insert(b.end(), t.begin(), t.end());
		test::append32(b, static_cast<std::uint32_t>(c.data.size() + 8));
		b.insert(b.end(), c.data.begin(), c.data.end());
	}
	test::put32(b, 8, static_cast<std::uint32_t>(b.size()));
	return b;
}

// 4-bit tiles: `count` tiles, tile t filled with colour index (t % 15) + 1, with sizes when given.
Blob tiles(std::uint16_t width, std::uint16_t height, std::uint32_t layout, bool sized = true) {
	const std::size_t count = std::size_t{width} * height;
	Blob d;
	test::append16(d, sized ? height : 0xFFFF);
	test::append16(d, sized ? width : 0xFFFF);
	test::append32(d, 3);
	test::append32(d, sized ? 0 : 0x10);
	test::append32(d, layout);
	test::append32(d, static_cast<std::uint32_t>(count * 32));
	test::append32(d, 24);
	for (std::size_t t = 0; t < count; ++t) {
		const auto v = static_cast<std::uint8_t>(t % 15 + 1);
		d.insert(d.end(), 32, static_cast<std::uint8_t>(v | v << 4));
	}
	return file("RGCN", {{"RAHC", d}}, 0x0101);
}

Blob palettes(std::size_t rows, const std::vector<std::uint16_t> &slots = {}) {
	Blob d;
	test::append16(d, 3);
	test::append16(d, 0);
	test::append32(d, 0);
	test::append32(d, 0x200);  // the declared size need not match (graphics-2d.md)
	test::append32(d, 16);
	for (std::size_t i = 0; i < rows * 16; ++i)
		test::append16(d, static_cast<std::uint32_t>(i & 0x7FFF));
	std::vector<Chunk> cs{{"TTLP", d}};
	if (!slots.empty()) {
		Blob m;
		test::append16(m, static_cast<std::uint32_t>(slots.size()));
		test::append16(m, 0xBEEF);
		test::append32(m, 8);
		for (std::uint16_t s : slots)
			test::append16(m, s);
		cs.push_back({"PMCP", m});
	}
	return file("RLCN", cs);
}

Blob screen(std::uint16_t width, std::uint16_t height, std::uint32_t kind,
			const std::function<std::uint16_t(std::size_t)> &entry) {
	const std::size_t count = std::size_t{width / 8u} * (height / 8u);
	const std::size_t bytes = kind == g2d::Screen::kindBytes ? 1 : 2;
	Blob d;
	test::append16(d, width);
	test::append16(d, height);
	test::append32(d, kind);
	test::append32(d, static_cast<std::uint32_t>(count * bytes));
	for (std::size_t i = 0; i < count; ++i) {
		if (bytes == 1)
			d.push_back(static_cast<std::uint8_t>(entry(i)));
		else
			test::append16(d, entry(i));
	}
	while (d.size() % 4 != 0)
		d.push_back(0);
	return file("RCSN", {{"NRCS", d}});
}

Blob labelsChunk(const std::vector<std::string> &names) {
	Blob d;
	std::uint32_t at = 0;
	for (const std::string &n : names) {
		test::append32(d, at);
		at += static_cast<std::uint32_t>(n.size() + 1);
	}
	for (const std::string &n : names) {
		d.insert(d.end(), n.begin(), n.end());
		d.push_back(0);
	}
	while (d.size() % 4 != 0)
		d.push_back(0);
	return d;
}

Blob txeu() {
	Blob d;
	test::append32(d, 0);
	return d;
}

// Two cells with bounds: one 16x16 sprite at (-8, -8) on tile 1, and one 8x8 flipped at (0, 0) on tile 0.
Blob cells() {
	Blob d;
	test::append16(d, 2);
	test::append16(d, 1);
	test::append32(d, 24);
	test::append32(d, 0);  // mapping 0: 32-byte step
	test::append32(d, 0);
	test::append32(d, 0);
	test::append32(d, 0);
	for (std::uint32_t c = 0; c < 2; ++c) {
		test::append16(d, 1);
		test::append16(d, 0);
		test::append32(d, c * 6);
		for (std::int32_t v : {8, 8, -8, -8})
			test::append16(d, static_cast<std::uint32_t>(v & 0xFFFF));
	}
	// y -8, square; x -8, size 1 (16x16); tile 1, palette 1.
	test::append16(d, 0xF8);
	test::append16(d, 0x1F8 | 1u << 14);
	test::append16(d, 1 | 1u << 12);
	// y 0, square; x 0 flipped in x, size 0; tile 0.
	test::append16(d, 0);
	test::append16(d, 1u << 12);
	test::append16(d, 0);
	return file("RECN", {{"KBEC", d}, {"LBAL", labelsChunk({"a", "b"})}, {"TXEU", txeu()}});
}

// One sequence of kind 2, two frames sharing nothing; one of kind 0.
Blob animations() {
	Blob d;
	test::append16(d, 2);
	test::append16(d, 3);
	test::append32(d, 24);
	test::append32(d, 24 + 32);
	test::append32(d, 24 + 32 + 24);
	test::append32(d, 0);
	test::append32(d, 0);
	// Sequences: count, loop, kind, 1, mode, first frame's byte offset.
	for (auto [count, kind, first] : {std::tuple{2u, 2u, 0u}, std::tuple{1u, 0u, 16u}}) {
		test::append16(d, count);
		test::append16(d, 0);
		test::append16(d, kind);
		test::append16(d, 1);
		test::append32(d, 2);
		test::append32(d, first);
	}
	// Frames: element offset, duration, BEEF.
	for (auto [off, duration] : {std::pair{0u, 4u}, std::pair{8u, 6u}, std::pair{16u, 2u}}) {
		test::append32(d, off);
		test::append16(d, duration);
		test::append16(d, 0xBEEF);
	}
	for (std::int32_t x : {5, -5}) {
		test::append16(d, 1);
		test::append16(d, 0xBEEF);
		test::append16(d, static_cast<std::uint32_t>(x & 0xFFFF));
		test::append16(d, 3);
	}
	test::append16(d, 1);
	test::append16(d, 0xCCCC);
	return file("RNAN", {{"KNBA", d}, {"LBAL", labelsChunk({"x", "y"})}, {"TXEU", txeu()}});
}

void readsGoodFiles() {
	auto t = g2d::readTiles(tiles(2, 1, 0));
	PT_CHECK(t && t->size && t->size->width == 2 && t->count() == 2 && !t->rows);
	PT_CHECK(t && t->pixel(1, 3, 3) == 2 && t->imagePixel(9, 0) == 2 && t->imagePixel(16, 0) == 0);
	auto sheet = g2d::readTiles(tiles(3, 1, 0, false));
	PT_CHECK(sheet && !sheet->size && sheet->count() == 3);

	auto p = g2d::readPalettes(palettes(2, {3, 7}));
	PT_CHECK(p && p->colors.size() == 32 && p->slots == (std::vector<std::uint16_t>{3, 7}));

	auto s = g2d::readScreen(screen(16, 8, 0, [](std::size_t i) { return static_cast<std::uint16_t>(i | 0x2400); }));
	PT_CHECK(s && s->entries.size() == 2 && s->entries[1].tile == 1 && s->entries[1].flipX && s->entries[1].palette == 2);
	auto bytes = g2d::readScreen(screen(16, 8, g2d::Screen::kindBytes, [](std::size_t i) { return static_cast<std::uint16_t>(i + 7); }));
	PT_CHECK(bytes && bytes->entries[1].tile == 8);

	auto c = g2d::readCells(cells());
	PT_CHECK(c && c->cells.size() == 2 && c->cells[0].oam.size() == 1);
	if (c) {
		const g2d::Oam &o = c->cells[0].oam[0];
		PT_CHECK(o.x == -8 && o.y == -8 && o.width() == 16 && o.tile == 1 && o.palette == 1);
		PT_CHECK(c->cells[1].oam[0].flipX && c->cells[0].bounds && c->cells[0].bounds->xMin == -8);
	}

	auto a = g2d::readAnimations(animations());
	PT_CHECK(a && a->sequences.size() == 2 && a->sequences[0].frames.size() == 2);
	if (a && a->sequences.size() == 2) {
		PT_CHECK(a->sequences[0].frames[1].element.x == -5 && a->sequences[0].frames[1].duration == 6);
		PT_CHECK(a->sequences[1].frames[0].element.cell == 1 && a->sequences[1].kind == 0);
	}
	PT_CHECK(g2d::kindOf(cells()) == g2d::Kind::Cells && !g2d::kindOf(test::text("NARC")));
}

using Reader = std::function<bool(rom::Bytes)>;

std::vector<std::pair<Blob, Reader>> samples() {
	return {
		{tiles(2, 2, 0), [](rom::Bytes b) { return g2d::readTiles(b).has_value(); }},
		{palettes(2, {0, 1}), [](rom::Bytes b) { return g2d::readPalettes(b).has_value(); }},
		{screen(16, 16, 0, [](std::size_t) { return std::uint16_t{0}; }),
		 [](rom::Bytes b) { return g2d::readScreen(b).has_value(); }},
		{cells(), [](rom::Bytes b) { return g2d::readCells(b).has_value(); }},
		{animations(), [](rom::Bytes b) { return g2d::readAnimations(b).has_value(); }},
	};
}

void refusesTruncated() {
	for (const auto &[good, read] : samples()) {
		PT_CHECK(read(good));
		for (std::size_t n = 0; n < good.size(); ++n)
			PT_CHECK(!read(rom::Bytes(good.data(), n)));
	}
}

// Every single-byte change in the headers is either refused or read without reaching outside the data. The point is
// that nothing crashes or reads out of bounds (the sanitizers watch); some changes are harmless.
void survivesCorruption() {
	for (const auto &[good, read] : samples()) {
		for (std::size_t at = 0; at < good.size(); ++at)
			for (std::uint8_t v : {std::uint8_t{0}, std::uint8_t{0xFF}, std::uint8_t{0x80}}) {
				Blob bad = good;
				bad[at] = v;
				(void)read(bad);
			}
	}
	Blob t = tiles(2, 1, 0);
	t[16 + 8 + 4] = 5;  // depth
	PT_CHECK(!g2d::readTiles(t));
	Blob s = screen(16, 8, 0, [](std::size_t) { return std::uint16_t{0}; });
	s[16 + 8 + 4] = 9;  // kind
	PT_CHECK(!g2d::readScreen(s));
	Blob p = palettes(1, {0});
	p[p.size() - 2] = 16;  // slot 16
	PT_CHECK(!g2d::readPalettes(p));
	Blob a = animations();
	a[16 + 8 + 24 + 32 + 6] = 0;  // first frame's BEEF
	PT_CHECK(!g2d::readAnimations(a));
	Blob c = cells();
	c[16 + 8 + 24 + 4] = 6;  // first cell's OAM offset
	PT_CHECK(!g2d::readCells(c));
}

void unscrambles() {
	auto t = g2d::readTiles(tiles(2, 1, 1));
	PT_CHECK(t.has_value());
	if (!t)
		return;
	// Scramble a blank-cornered image the way the data is stored, then undo it both ways.
	std::fill(t->data.begin(), t->data.begin() + 8, std::uint8_t{0});
	const g2d::Tiles plain = *t;
	for (bool backward : {false, true}) {
		g2d::Tiles s = plain;
		if (backward)
			std::fill(s.data.end() - 2, s.data.end(), std::uint8_t{0});
		const g2d::Tiles want = s;
		const std::size_t words = s.data.size() / 2;
		std::uint16_t key = 0x1234;
		for (std::size_t k = 0; k < words; ++k) {
			const std::size_t i = backward ? words - 1 - k : k;
			s.data[2 * i] ^= static_cast<std::uint8_t>(key);
			s.data[2 * i + 1] ^= static_cast<std::uint8_t>(key >> 8);
			key = static_cast<std::uint16_t>(key * 0x4E6Du + 0x6073u);
		}
		auto u = g2d::unscramble(s, backward);
		PT_CHECK(u && u->data == want.data);
	}
	auto notRows = g2d::readTiles(tiles(2, 1, 0));
	PT_CHECK(notRows && !g2d::unscramble(*notRows, false));
	PT_CHECK(g2d::scrambledBackward("poketool/pokegra/pokegra.narc") == true);
	PT_CHECK(g2d::scrambledBackward("poketool/pokegra/pl_pokegra.narc") == false);
	PT_CHECK(!g2d::scrambledBackward("graphic/box.narc"));
}

void screenBlocks() {
	// 512 x 256: tile index is the block number, so the left half reads block 0 and the right half block 1.
	auto s = g2d::readScreen(screen(512, 256, 0, [](std::size_t i) { return static_cast<std::uint16_t>(i / 1024); }));
	PT_CHECK(s && s->at(0, 0).tile == 0 && s->at(31, 31).tile == 0 && s->at(32, 0).tile == 1 && s->at(63, 31).tile == 1);
	auto affine = g2d::readScreen(screen(512, 256, g2d::Screen::kindAffine,
										 [](std::size_t i) { return static_cast<std::uint16_t>(i / 64); }));
	PT_CHECK(affine && affine->at(40, 3).tile == 3);
}

void converts() {
	auto t = g2d::readTiles(tiles(2, 1, 0));
	auto p = g2d::readPalettes(palettes(2));
	PT_CHECK(t && p);
	if (!t || !p)
		return;
	auto image = convert::tilesImage(*t, *p, 1);
	PT_CHECK(image && image->width == 16 && image->height == 8);
	// Tile 1 is colour index 2 of row 1: colour 18, whose red is 18 of 31.
	PT_CHECK(image && image->rgba[(8 * 4) + 0] == ((18 << 3) | (18 >> 2)) && image->rgba[8 * 4 + 3] == 255);

	auto s = g2d::readScreen(screen(16, 8, 0, [](std::size_t i) { return static_cast<std::uint16_t>((1 - i) | 0x1000); }));
	auto si = convert::screenImage(*s, *t, *p);
	PT_CHECK(si && si->rgba[3] == 255 && si->rgba[0] == image->rgba[8 * 4]);

	auto sheet = g2d::readTiles(tiles(5, 1, 0, false));
	auto c = g2d::readCells(cells());
	PT_CHECK(sheet && c);
	if (!sheet || !c)
		return;
	auto ci = convert::cellImage(*c, 0, *sheet, *p, {.half = 16});
	PT_CHECK(ci && ci->width == 32);
	// The 16x16 sprite covers (8..23, 8..23); its tiles are 1, 2, 3, 4 in order (one-dimensional).
	auto alpha = [&](unsigned x, unsigned y) { return ci->rgba[(std::size_t{y} * 32 + x) * 4 + 3]; };
	PT_CHECK(ci && alpha(8, 8) == 255 && alpha(23, 23) == 255 && alpha(7, 8) == 0 && alpha(24, 24) == 0);
	PT_CHECK(!convert::cellImage(*c, 2, *sheet, *p));
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("g2d_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	std::size_t counts[5] = {};
	std::size_t failed = 0;
	auto readOne = [&](rom::Bytes b) {
		auto kind = g2d::kindOf(b);
		if (!kind)
			return;
		bool ok = false;
		switch (*kind) {
		case g2d::Kind::Tiles: ok = g2d::readTiles(b).has_value(); break;
		case g2d::Kind::Palettes: ok = g2d::readPalettes(b).has_value(); break;
		case g2d::Kind::Screen: ok = g2d::readScreen(b).has_value(); break;
		case g2d::Kind::Cells: ok = g2d::readCells(b).has_value(); break;
		case g2d::Kind::Animations: ok = g2d::readAnimations(b).has_value(); break;
		}
		counts[static_cast<int>(*kind)] += ok;
		failed += !ok;
	};
	std::vector<std::vector<std::uint8_t>> archives;
	for (std::size_t id = 0; id < image->files().size(); ++id) {
		auto f = image->file(id);
		if (!f)
			continue;
		if (fs::Archive::looksLikeArchive(*f))
			archives.emplace_back(f->begin(), f->end());
		else
			readOne(*f);
	}
	while (!archives.empty()) {
		const std::vector<std::uint8_t> data = std::move(archives.back());
		archives.pop_back();
		auto a = fs::Archive::read(data);
		PT_CHECK(a.has_value());
		if (!a)
			continue;
		for (std::size_t i = 0; i < a->size(); ++i) {
			auto m = a->member(i);
			if (!m)
				continue;
			if (fs::Archive::looksLikeArchive(*m)) {
				archives.emplace_back(m->begin(), m->end());
				continue;
			}
			auto unpacked = fs::unpackMember(*m);
			readOne(unpacked ? rom::Bytes(*unpacked) : *m);
		}
	}
	PT_CHECK(failed == 0);
	PT_CHECK(counts[0] == 8220 && counts[1] == 4251 && counts[2] == 1001 && counts[3] == 814 && counts[4] == 801);
	std::printf("g2d_test: player's ROM: %zu tiles, %zu palettes, %zu screens, %zu cells, %zu animations; %zu refused\n",
				counts[0], counts[1], counts[2], counts[3], counts[4], failed);
}

}  // namespace

int main() {
	readsGoodFiles();
	refusesTruncated();
	survivesCorruption();
	unscrambles();
	screenBlocks();
	converts();
	playersRom();
	return test::finish("g2d_test");
}
