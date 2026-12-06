#include "formats/g2d.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

namespace pt::formats::g2d {

namespace {

constexpr std::uint16_t noSize = 0xFFFF;
constexpr std::uint16_t beef = 0xBEEF;

std::unexpected<Error> fail(std::string what) { return std::unexpected(Error{std::move(what)}); }

struct Chunk {
	std::array<char, 4> tag{};
	std::size_t start = 0, end = 0;  // the chunk's data, after its 8-byte head
	Bytes data;
};

bool tagIs(const Chunk &c, std::string_view tag) { return std::string_view(c.tag.data(), 4) == tag; }

// The common header and the chunks. One old file stores no byte order mark and sizes 8 short (graphics-2d.md).
Result<std::vector<Chunk>> chunks(Bytes file, std::string_view tag) {
	if (!rom::fits(file, 0, 16) || std::string_view(reinterpret_cast<const char *>(file.data()), 4) != tag) {
		return fail("not a " + std::string(tag) + " file");
	}
	const bool old = file[4] == 0 && file[5] == 0;
	if (!old && (file[4] != 0xFF || file[5] != 0xFE)) {
		return fail("2D file: byte order mark");
	}
	const std::size_t shortBy = old ? 8 : 0;
	const std::size_t size = std::size_t{rom::le32(file, 8)} + shortBy;
	if (size != file.size() || rom::le16(file, 12) != 16) {
		return fail("2D file: header size or file size");
	}
	std::vector<Chunk> out;
	std::size_t at = 16;
	for (unsigned i = 0, n = rom::le16(file, 14); i < n; ++i) {
		if (!rom::fits(file, at, 8)) {
			return fail("2D file: chunk header past the end");
		}
		const std::size_t length = std::size_t{rom::le32(file, at + 4)} + shortBy;
		if (length < 8 || !rom::fits(file, at, length)) {
			return fail("2D file: chunk size");
		}
		Chunk c;
		std::copy_n(file.begin() + static_cast<std::ptrdiff_t>(at), 4, c.tag.begin());
		c.start = at + 8;
		c.end = at + length;
		c.data = file.subspan(c.start, length - 8);
		out.push_back(c);
		at += length;
	}
	if (at != file.size()) {
		return fail("2D file: chunks do not fill the file");
	}
	return out;
}

// The labels and TXEU chunks that end cells and animations.
Result<void> labelsAndEnd(const std::vector<Chunk> &cs) {
	if (cs.size() != 3 || !tagIs(cs[1], "LBAL") || !tagIs(cs[2], "TXEU") || cs[2].data.size() != 4) {
		return fail("LBAL and TXEU must follow");
	}
	return {};
}

std::int16_t s16(Bytes d, std::size_t at) { return static_cast<std::int16_t>(rom::le16(d, at)); }
std::int32_t s32(Bytes d, std::size_t at) { return static_cast<std::int32_t>(rom::le32(d, at)); }

Oam readOam(std::uint16_t a0, std::uint16_t a1, std::uint16_t a2) {
	Oam o;
	o.y = static_cast<std::int16_t>(static_cast<std::int8_t>(a0 & 0xFF));
	o.affine = (a0 >> 8 & 1) != 0;
	o.doubleSize = o.affine && (a0 >> 9 & 1) != 0;
	o.bits8 = (a0 >> 13 & 1) != 0;
	o.shape = static_cast<std::uint8_t>(a0 >> 14);
	const int x = a1 & 0x1FF;
	o.x = static_cast<std::int16_t>(x >= 0x100 ? x - 0x200 : x);
	if (!o.affine) {
		o.flipX = (a1 >> 12 & 1) != 0;
		o.flipY = (a1 >> 13 & 1) != 0;
	}
	o.size = static_cast<std::uint8_t>(a1 >> 14);
	o.tile = a2 & 0x3FF;
	o.priority = static_cast<std::uint8_t>(a2 >> 10 & 3);
	o.palette = static_cast<std::uint8_t>(a2 >> 12);
	return o;
}

// Width and height in pixels by shape (square, wide, tall) and size, as the console has them.
constexpr std::array<std::array<std::array<std::uint8_t, 2>, 4>, 3> oamSizes{{
	{{{8, 8}, {16, 16}, {32, 32}, {64, 64}}},
	{{{16, 8}, {32, 8}, {32, 16}, {64, 32}}},
	{{{8, 16}, {8, 32}, {16, 32}, {32, 64}}},
}};

}  // namespace

unsigned Oam::width() const { return shape < 3 ? oamSizes[shape][size][0] : 0; }
unsigned Oam::height() const { return shape < 3 ? oamSizes[shape][size][1] : 0; }

std::uint8_t Tiles::pixel(std::size_t tile, unsigned x, unsigned y) const {
	const std::size_t at = tile * tileBytes();
	if (x >= 8 || y >= 8 || at + tileBytes() > data.size()) {
		return 0;
	}
	if (bits == 8) {
		return data[at + y * 8 + x];
	}
	const std::uint8_t pair = data[at + y * 4 + x / 2];
	return static_cast<std::uint8_t>((x & 1) != 0 ? pair >> 4 : pair & 0xF);
}

std::uint8_t Tiles::imagePixel(unsigned x, unsigned y) const {
	if (!size || x >= size->width * 8u || y >= size->height * 8u) {
		return 0;
	}
	if (!rows) {
		return pixel(std::size_t{y / 8} * size->width + x / 8, x % 8, y % 8);
	}
	const std::size_t index = std::size_t{y} * size->width * 8 + x;
	if (bits == 8) {
		return index < data.size() ? data[index] : 0;
	}
	if (index / 2 >= data.size()) {
		return 0;
	}
	const std::uint8_t pair = data[index / 2];
	return static_cast<std::uint8_t>((index & 1) != 0 ? pair >> 4 : pair & 0xF);
}

const ScreenEntry &Screen::at(unsigned x, unsigned y) const {
	const unsigned tw = width / 8u, th = height / 8u;
	std::size_t index = std::size_t{y} * tw + x;
	// Text screens wider than one hardware block are stored block by block (likely, graphics-2d.md).
	if (kind != kindAffine && kind != kindBytes && tw > 32 && tw % 32 == 0) {
		const unsigned band = y / 32, rowsInBand = std::min(32u, th - band * 32);
		index = std::size_t{band} * 32 * tw + std::size_t{x / 32} * 32 * rowsInBand + (y % 32) * 32 + x % 32;
	}
	return entries[std::min(index, entries.size() - 1)];
}

Result<Tiles> readTiles(Bytes file) {
	auto cs = chunks(file, "RGCN");
	if (!cs) {
		return std::unexpected(cs.error());
	}
	if (cs->empty() || cs->size() > 2 || !tagIs((*cs)[0], "RAHC")) {
		return fail("tiles: RAHC chunk, then SOPC at most");
	}
	const Bytes d = (*cs)[0].data;
	if (!rom::fits(d, 0, 24)) {
		return fail("tiles: header past the chunk");
	}
	const std::uint16_t h = rom::le16(d, 0), w = rom::le16(d, 2);
	const std::uint32_t depth = rom::le32(d, 4), size = rom::le32(d, 16), at = rom::le32(d, 20);
	Tiles t;
	t.mapping = rom::le32(d, 8);
	t.layout = rom::le32(d, 12);
	if (depth != 3 && depth != 4) {
		return fail("tiles: depth " + std::to_string(depth));
	}
	t.bits = depth == 3 ? 4 : 8;
	if (at != 24 || std::size_t{size} != d.size() - 24 || size % t.tileBytes() != 0) {
		return fail("tiles: data size or offset");
	}
	if ((h == noSize) != (w == noSize) || (h == noSize) != (t.mapping != 0)) {
		return fail("tiles: sizes and mapping disagree");
	}
	if (h != noSize) {
		if (std::size_t{h} * w * t.tileBytes() != size) {
			return fail("tiles: sizes do not fill the data");
		}
		t.size = Size{w, h};
		if (t.layout > 1) {
			return fail("tiles: layout word");
		}
		t.rows = t.layout == 1;
	} else if (t.layout != 0 && t.layout != 0x100) {
		return fail("tiles: layout word");
	}
	if (cs->size() == 2) {
		const Chunk &s = (*cs)[1];
		if (!tagIs(s, "SOPC") || s.data.size() != 8 || rom::le32(s.data, 0) != 0) {
			return fail("tiles: SOPC");
		}
		const std::uint16_t sw = rom::le16(s.data, 4), sh = rom::le16(s.data, 6);
		if (std::size_t{sw} * sh * t.tileBytes() != size || (t.size && (sw != w || sh != h))) {
			return fail("tiles: SOPC sizes");
		}
	}
	t.data.assign(d.begin() + 24, d.end());
	return t;
}

Result<Palettes> readPalettes(Bytes file) {
	auto cs = chunks(file, "RLCN");
	if (!cs) {
		return std::unexpected(cs.error());
	}
	if (cs->empty() || cs->size() > 2 || !tagIs((*cs)[0], "TTLP")) {
		return fail("palettes: TTLP chunk, then PMCP at most");
	}
	const Bytes d = (*cs)[0].data;
	if (!rom::fits(d, 0, 16) || rom::le32(d, 12) != 16) {
		return fail("palettes: header");
	}
	const std::uint16_t depth = rom::le16(d, 0);
	const std::uint32_t ext = rom::le32(d, 4);
	if ((depth != 3 && depth != 4) || ext > 1) {
		return fail("palettes: depth or extended word");
	}
	Palettes p;
	p.bits = depth == 3 ? 4 : 8;
	p.extended = ext == 1;
	const std::size_t have = d.size() - 16;
	if (have == 0 || have % 32 != 0) {
		return fail("palettes: colours are not whole rows of 16");
	}
	for (std::size_t at = 16; at < d.size(); at += 2) {
		p.colors.push_back(rom::le16(d, at));
	}
	if (cs->size() == 2) {
		const Bytes m = (*cs)[1].data;
		if (!tagIs((*cs)[1], "PMCP") || !rom::fits(m, 0, 8) || rom::le16(m, 2) != beef || rom::le32(m, 4) != 8) {
			return fail("palettes: PMCP header");
		}
		const std::size_t n = rom::le16(m, 0);
		if (m.size() != 8 + 2 * n || have != n * (p.bits == 4 ? 32 : 512)) {
			return fail("palettes: PMCP size");
		}
		for (std::size_t i = 0; i < n; ++i) {
			const std::uint16_t slot = rom::le16(m, 8 + 2 * i);
			if (slot >= 16 || (!p.slots.empty() && slot <= p.slots.back())) {
				return fail("palettes: PMCP slots");
			}
			p.slots.push_back(slot);
		}
	}
	return p;
}

Result<Screen> readScreen(Bytes file) {
	auto cs = chunks(file, "RCSN");
	if (!cs) {
		return std::unexpected(cs.error());
	}
	if (cs->size() != 1 || !tagIs((*cs)[0], "NRCS")) {
		return fail("screen: one NRCS chunk");
	}
	const Bytes d = (*cs)[0].data;
	if (!rom::fits(d, 0, 12)) {
		return fail("screen: header past the chunk");
	}
	Screen s;
	s.width = rom::le16(d, 0);
	s.height = rom::le16(d, 2);
	s.kind = rom::le32(d, 4);
	const std::uint32_t size = rom::le32(d, 8);
	const std::size_t entryBytes = s.kind == Screen::kindBytes ? 1 : 2;
	const std::size_t count = std::size_t{s.width / 8u} * (s.height / 8u);
	if (s.width % 8 != 0 || s.height % 8 != 0 || count == 0 || size != count * entryBytes ||
		!rom::fits(d, 12, size) || d.size() - 12 - size >= 4) {
		return fail("screen: sizes");
	}
	if (s.kind != 0 && s.kind != 1 && s.kind != 2 && s.kind != Screen::kindBytes && s.kind != Screen::kindAffine) {
		return fail("screen: kind word");
	}
	s.entries.reserve(count);
	for (std::size_t i = 0; i < count; ++i) {
		if (entryBytes == 1) {
			s.entries.push_back(ScreenEntry{d[12 + i], false, false, 0});
			continue;
		}
		const std::uint16_t e = rom::le16(d, 12 + 2 * i);
		s.entries.push_back(ScreenEntry{static_cast<std::uint16_t>(e & 0x3FF), (e >> 10 & 1) != 0, (e >> 11 & 1) != 0,
										static_cast<std::uint8_t>(e >> 12)});
	}
	return s;
}

Result<Cells> readCells(Bytes file) {
	auto cs = chunks(file, "RECN");
	if (!cs) {
		return std::unexpected(cs.error());
	}
	if (cs->empty() || !tagIs((*cs)[0], "KBEC")) {
		return fail("cells: KBEC chunk first");
	}
	if (auto end = labelsAndEnd(*cs); !end) {
		return std::unexpected(end.error());
	}
	const Bytes d = (*cs)[0].data;
	if (!rom::fits(d, 0, 24)) {
		return fail("cells: header past the chunk");
	}
	const std::size_t n = rom::le16(d, 0);
	const std::uint16_t ext = rom::le16(d, 2);
	const std::uint32_t at = rom::le32(d, 4), vram = rom::le32(d, 12), user = rom::le32(d, 20);
	Cells out;
	out.mapping = rom::le32(d, 8);
	if (ext > 1 || at != 24 || out.mapping > 2) {
		return fail("cells: header words");
	}
	const std::size_t record = ext != 0 ? 16 : 8, oam = at + record * n;
	if (!rom::fits(d, at, record * n)) {
		return fail("cells: records past the chunk");
	}
	const std::size_t partEnd = vram != 0 ? vram : user != 0 ? user : d.size();
	if (partEnd > d.size() || partEnd < oam) {
		return fail("cells: part offsets");
	}
	std::size_t next = 0;
	for (std::size_t i = 0; i < n; ++i) {
		const std::size_t r = at + record * i;
		const std::size_t count = rom::le16(d, r);
		const std::uint32_t off = rom::le32(d, r + 4);
		if (off != next || oam + off + 6 * count > partEnd) {
			return fail("cells: OAM of cell " + std::to_string(i));
		}
		Cell c;
		c.attributes = rom::le16(d, r + 2);
		for (std::size_t k = 0; k < count; ++k) {
			const std::size_t o = oam + off + 6 * k;
			c.oam.push_back(readOam(rom::le16(d, o), rom::le16(d, o + 2), rom::le16(d, o + 4)));
			if (c.oam.back().shape == 3) {
				return fail("cells: OAM shape 3");
			}
		}
		if (ext != 0) {
			c.bounds = Bounds{s16(d, r + 8), s16(d, r + 10), s16(d, r + 12), s16(d, r + 14)};
		}
		next = off + 6 * count;
		out.cells.push_back(std::move(c));
	}
	if (partEnd < oam + next || partEnd - (oam + next) > 2) {
		return fail("cells: bytes after the OAM");
	}
	if (vram != 0) {
		if (!rom::fits(d, vram, 8 + 8 * n) || rom::le32(d, vram + 4) != 8) {
			return fail("cells: VRAM transfer part");
		}
		std::uint32_t start = 0;
		for (std::size_t i = 0; i < n; ++i) {
			const std::uint32_t o = rom::le32(d, vram + 8 + 8 * i), size = rom::le32(d, vram + 12 + 8 * i);
			if (o != start) {
				return fail("cells: VRAM transfer ranges out of order");
			}
			out.cells[i].tilesOffset = o;
			start += size;
		}
	}
	if (user != 0 && (!rom::fits(d, user, 16) || std::string_view(reinterpret_cast<const char *>(d.data()) + user, 4) != "TACU" ||
					  std::size_t{user} + rom::le32(d, user + 4) != d.size())) {
		return fail("cells: TACU");
	}
	return out;
}

Result<Animations> readAnimations(Bytes file) {
	auto cs = chunks(file, "RNAN");
	if (!cs) {
		return std::unexpected(cs.error());
	}
	if (cs->empty() || !tagIs((*cs)[0], "KNBA")) {
		return fail("animations: KNBA chunk first");
	}
	if (auto end = labelsAndEnd(*cs); !end) {
		return std::unexpected(end.error());
	}
	const Bytes d = (*cs)[0].data;
	if (!rom::fits(d, 0, 24)) {
		return fail("animations: header past the chunk");
	}
	const std::size_t n = rom::le16(d, 0), frames = rom::le16(d, 2);
	const std::size_t at = rom::le32(d, 4), frameAt = rom::le32(d, 8), dataAt = rom::le32(d, 12),
					  user = rom::le32(d, 20);
	if (at != 24 || frameAt != at + 16 * n || dataAt != frameAt + 8 * frames || dataAt > d.size()) {
		return fail("animations: header offsets");
	}
	const std::size_t dataEnd = user != 0 ? user : d.size();
	if (dataEnd < dataAt || dataEnd > d.size()) {
		return fail("animations: TAAU offset");
	}
	Animations out;
	std::size_t total = 0;
	for (std::size_t i = 0; i < n; ++i) {
		const std::size_t s = at + 16 * i;
		const std::size_t count = rom::le16(d, s);
		Sequence q;
		q.loop = rom::le16(d, s + 2);
		q.kind = rom::le16(d, s + 4);
		q.mode = rom::le32(d, s + 8);
		const std::uint32_t first = rom::le32(d, s + 12);
		if (q.kind > 2 || (count != 0 && q.loop >= count) || first != 8 * total || total + count > frames) {
			return fail("animations: sequence " + std::to_string(i));
		}
		const std::size_t elementBytes = q.kind == 0 ? 2 : q.kind == 1 ? 16 : 8;
		for (std::size_t f = 0; f < count; ++f) {
			const std::size_t fr = frameAt + first + 8 * f;
			const std::size_t e = dataAt + rom::le32(d, fr);
			if (rom::le16(d, fr + 6) != beef || e + elementBytes > dataEnd) {
				return fail("animations: frame " + std::to_string(f) + " of sequence " + std::to_string(i));
			}
			Frame frame;
			frame.duration = rom::le16(d, fr + 4);
			frame.element.cell = rom::le16(d, e);
			if (q.kind == 1) {
				frame.element.rotation = rom::le16(d, e + 2);
				frame.element.scaleX = s32(d, e + 4);
				frame.element.scaleY = s32(d, e + 8);
				frame.element.x = s16(d, e + 12);
				frame.element.y = s16(d, e + 14);
			} else if (q.kind == 2) {
				if (rom::le16(d, e + 2) != beef) {
					return fail("animations: element of kind 2");
				}
				frame.element.x = s16(d, e + 4);
				frame.element.y = s16(d, e + 6);
			}
			q.frames.push_back(frame);
		}
		total += count;
		out.sequences.push_back(std::move(q));
	}
	if (total != frames) {
		return fail("animations: frame count");
	}
	if (user != 0 && (!rom::fits(d, user, 16) || std::string_view(reinterpret_cast<const char *>(d.data()) + user, 4) != "TAAU" ||
					  user + rom::le32(d, user + 4) != d.size())) {
		return fail("animations: TAAU");
	}
	return out;
}

std::optional<Kind> kindOf(Bytes file) {
	if (file.size() < 4) {
		return std::nullopt;
	}
	const std::string_view tag(reinterpret_cast<const char *>(file.data()), 4);
	if (tag == "RGCN") return Kind::Tiles;
	if (tag == "RLCN") return Kind::Palettes;
	if (tag == "RCSN") return Kind::Screen;
	if (tag == "RECN") return Kind::Cells;
	if (tag == "RNAN") return Kind::Animations;
	return std::nullopt;
}

Result<Tiles> unscramble(Tiles tiles, bool backward) {
	if (tiles.bits != 4 || !tiles.rows || tiles.data.size() < 2 || tiles.data.size() % 2 != 0) {
		return fail("unscramble: only 4-bit tiles stored row by row are scrambled");
	}
	const std::size_t words = tiles.data.size() / 2;
	auto word = [&](std::size_t i) { return static_cast<std::uint16_t>(tiles.data[2 * i] | tiles.data[2 * i + 1] << 8); };
	std::uint16_t key = word(backward ? words - 1 : 0);
	for (std::size_t k = 0; k < words; ++k) {
		const std::size_t i = backward ? words - 1 - k : k;
		const std::uint16_t plain = static_cast<std::uint16_t>(word(i) ^ key);
		tiles.data[2 * i] = static_cast<std::uint8_t>(plain);
		tiles.data[2 * i + 1] = static_cast<std::uint8_t>(plain >> 8);
		key = static_cast<std::uint16_t>(key * 0x4E6Du + 0x6073u);
	}
	return tiles;
}

std::optional<bool> scrambledBackward(std::string_view archivePath) {
	for (std::string_view forward : {"poketool/pokegra/pl_pokegra.narc", "poketool/pokegra/pl_otherpoke.narc",
									 "poketool/trgra/trfgra.narc", "poketool/trgra/trbgra.narc"}) {
		if (archivePath == forward) return false;
	}
	if (archivePath == "poketool/pokegra/pokegra.narc" || archivePath == "poketool/pokegra/otherpoke.narc") {
		return true;
	}
	return std::nullopt;
}

}  // namespace pt::formats::g2d
