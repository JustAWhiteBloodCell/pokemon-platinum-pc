#pragma once

// Synthetic cartridge images and archives for the rom and fs tests, laid out as docs/re/rom.md and archives.md say.
// No game data: every byte is made here.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "rom/bytes.h"

namespace pt::test {

inline int failures = 0;

#define PT_CHECK(cond)                                                                                               \
	do {                                                                                                             \
		if (!(cond)) {                                                                                               \
			std::fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #cond);                           \
			++::pt::test::failures;                                                                                  \
		}                                                                                                            \
	} while (false)

using Blob = std::vector<std::uint8_t>;

inline void put16(Blob &b, std::size_t at, std::uint32_t v) {
	b[at] = static_cast<std::uint8_t>(v);
	b[at + 1] = static_cast<std::uint8_t>(v >> 8);
}

inline void put32(Blob &b, std::size_t at, std::uint32_t v) {
	put16(b, at, v & 0xFFFF);
	put16(b, at + 2, v >> 16);
}

inline void append16(Blob &b, std::uint32_t v) {
	b.resize(b.size() + 2);
	put16(b, b.size() - 2, v);
}

inline void append32(Blob &b, std::uint32_t v) {
	b.resize(b.size() + 4);
	put32(b, b.size() - 4, v);
}

inline Blob text(std::string_view s) { return Blob(s.begin(), s.end()); }

// A directory: names to file contents or subdirectories. Files are listed before subdirectories, each in name order.
struct Dir {
	std::map<std::string, Blob> files;
	std::map<std::string, Dir> dirs;
};

// The file name table for `root`, with file ids from `firstId`; `files` receives the files in id order.
inline Blob buildFnt(const Dir &root, std::uint16_t firstId, std::vector<Blob> &files) {
	struct Flat {
		const Dir *dir;
		std::uint16_t parent;
		std::uint16_t first;
		Blob list;
	};
	std::vector<Flat> flat;
	// Breadth-first: each directory's index is known before its list is written.
	flat.push_back({&root, 0, 0, {}});
	for (std::size_t i = 0; i < flat.size(); ++i)
		for (const auto &[name, sub] : flat[i].dir->dirs)
			flat.push_back({&sub, static_cast<std::uint16_t>(0xF000 + i), 0, {}});
	std::uint16_t next = firstId;
	std::size_t child = 1;
	for (Flat &f : flat) {
		f.first = next;
		for (const auto &[name, data] : f.dir->files) {
			f.list.push_back(static_cast<std::uint8_t>(name.size()));
			f.list.insert(f.list.end(), name.begin(), name.end());
			files.push_back(data);
			++next;
		}
		for (const auto &[name, sub] : f.dir->dirs) {
			f.list.push_back(static_cast<std::uint8_t>(0x80 | name.size()));
			f.list.insert(f.list.end(), name.begin(), name.end());
			append16(f.list, static_cast<std::uint32_t>(0xF000 + child++));
		}
		f.list.push_back(0);
	}
	Blob fnt;
	std::size_t offset = 8 * flat.size();
	for (std::size_t i = 0; i < flat.size(); ++i) {
		append32(fnt, static_cast<std::uint32_t>(offset));
		append16(fnt, flat[i].first);
		append16(fnt, i == 0 ? static_cast<std::uint32_t>(flat.size()) : flat[i].parent);
		offset += flat[i].list.size();
	}
	for (const Flat &f : flat)
		fnt.insert(fnt.end(), f.list.begin(), f.list.end());
	return fnt;
}

struct Built {
	Blob image;
	std::size_t fntOffset = 0;
	std::size_t fatOffset = 0;
	std::size_t overlayOffset = 0;
};

inline void pad(Blob &b, std::size_t alignment, std::uint8_t fill = 0xFF) {
	while (b.size() % alignment != 0)
		b.push_back(fill);
}

inline void sealHeader(Blob &image) {
	put16(image, 0x15C, rom::crc16(rom::Bytes(image).subspan(0xC0, 0x9C)));
	put16(image, 0x15E, rom::crc16(rom::Bytes(image).first(0x15E)));
}

inline Built buildRom(const Dir &root, const std::vector<Blob> &overlays, std::string_view gameCode = "CPUE",
                      std::uint8_t version = 0) {
	std::vector<Blob> files(overlays);
	Blob fnt = buildFnt(root, static_cast<std::uint16_t>(overlays.size()), files);
	Built b;
	Blob &img = b.image;
	img.assign(0x4000, 0);
	auto place = [&](const Blob &data) {
		std::size_t at = img.size();
		img.insert(img.end(), data.begin(), data.end());
		pad(img, 0x200);
		return at;
	};
	std::size_t arm9 = place(Blob(0x100, 0));
	Blob table;
	for (std::size_t i = 0; i < overlays.size(); ++i) {
		std::uint32_t id = static_cast<std::uint32_t>(i);
		for (std::uint32_t v : {id, 0x02100000u, static_cast<std::uint32_t>(overlays[i].size()), 0u, 0x02100000u,
		                        0x02100000u, id, 0u})
			append32(table, v);
	}
	b.overlayOffset = place(table);
	std::size_t arm7 = place(Blob(0x40, 0));
	b.fntOffset = place(fnt);
	b.fatOffset = place(Blob(8 * files.size(), 0));
	std::size_t used = img.size();
	for (std::size_t i = 0; i < files.size(); ++i) {
		std::size_t at = place(files[i]);
		used = at + files[i].size();
		put32(img, b.fatOffset + 8 * i, static_cast<std::uint32_t>(at));
		put32(img, b.fatOffset + 8 * i + 4, static_cast<std::uint32_t>(used));
	}
	for (std::size_t i = 0; i < 4; ++i)
		img[0x0C + i] = static_cast<std::uint8_t>(gameCode[i]);
	img[0x1E] = version;
	put32(img, 0x20, static_cast<std::uint32_t>(arm9));
	put32(img, 0x2C, 0x100);
	put32(img, 0x30, static_cast<std::uint32_t>(arm7));
	put32(img, 0x3C, 0x40);
	put32(img, 0x40, static_cast<std::uint32_t>(b.fntOffset));
	put32(img, 0x44, static_cast<std::uint32_t>(fnt.size()));
	put32(img, 0x48, static_cast<std::uint32_t>(b.fatOffset));
	put32(img, 0x4C, static_cast<std::uint32_t>(8 * files.size()));
	put32(img, 0x50, static_cast<std::uint32_t>(b.overlayOffset));
	put32(img, 0x54, static_cast<std::uint32_t>(table.size()));
	put32(img, 0x80, static_cast<std::uint32_t>(used));
	sealHeader(img);
	return b;
}

inline Blob buildArchive(const std::vector<Blob> &members) {
	Blob image, entries;
	for (const Blob &m : members) {
		pad(image, 4);
		append32(entries, static_cast<std::uint32_t>(image.size()));
		append32(entries, static_cast<std::uint32_t>(image.size() + m.size()));
		image.insert(image.end(), m.begin(), m.end());
	}
	pad(image, 4);
	Blob out = text("NARC");
	out.insert(out.end(), {0xFE, 0xFF, 0x00, 0x01});
	append32(out, 0);  // size, below
	append16(out, 16);
	append16(out, 3);
	Blob chunk = text("BTAF");
	append32(chunk, static_cast<std::uint32_t>(12 + entries.size()));
	append16(chunk, static_cast<std::uint32_t>(members.size()));
	append16(chunk, 0);
	chunk.insert(chunk.end(), entries.begin(), entries.end());
	out.insert(out.end(), chunk.begin(), chunk.end());
	Blob names = text("BTNF");
	append32(names, 16);
	for (std::uint32_t v : {4u, 0x00010000u})
		append32(names, v);
	out.insert(out.end(), names.begin(), names.end());
	Blob gmif = text("GMIF");
	append32(gmif, static_cast<std::uint32_t>(8 + image.size()));
	gmif.insert(gmif.end(), image.begin(), image.end());
	out.insert(out.end(), gmif.begin(), gmif.end());
	put32(out, 8, static_cast<std::uint32_t>(out.size()));
	return out;
}

// An LZ10 stream of literals only: valid, if not small.
inline Blob lz10Literals(const Blob &data) {
	Blob out{0x10};
	out.push_back(static_cast<std::uint8_t>(data.size()));
	out.push_back(static_cast<std::uint8_t>(data.size() >> 8));
	out.push_back(static_cast<std::uint8_t>(data.size() >> 16));
	for (std::size_t i = 0; i < data.size(); i += 8) {
		out.push_back(0);
		for (std::size_t k = i; k < data.size() && k < i + 8; ++k)
			out.push_back(data[k]);
	}
	return out;
}

inline int finish(const char *name) {
	if (failures != 0) {
		std::fprintf(stderr, "%s: %d checks failed\n", name, failures);
		return EXIT_FAILURE;
	}
	std::printf("%s: ok\n", name);
	return EXIT_SUCCESS;
}

}  // namespace pt::test
