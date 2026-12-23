#pragma once
// A synthetic battery save for the save tests: party entries, a half filled with known values, and its seals.
#include <algorithm>
#include <cstdint>

#include "formats/save.h"
#include "rom_fixture.h"

namespace pt::test::save {

using formats::saveBlockOffset, formats::saveBlockSize, formats::saveFooterSize, formats::saveHalfSize;

inline constexpr std::size_t entrySize = formats::partyEntrySize;

// Encrypts `size` bytes at `at` in place with the game's LCG from `seed`; the same XOR decrypts.
inline void crypt(Blob &b, std::size_t at, std::size_t size, std::uint32_t seed) {
	std::uint32_t x = seed;
	for (std::size_t i = 0; i < size; i += 2) {
		x = x * 0x41C64E6Du + 0x6073u;
		std::uint32_t v = (b[at + i] | static_cast<std::uint32_t>(b[at + i + 1]) << 8) ^ (x >> 16);
		test::put16(b, at + i, v & 0xFFFF);
	}
}

// A party entry: sections filled with a pattern, battle values level, HP, max HP and stats.
inline Blob entry(std::uint32_t personality, std::uint8_t level) {
	Blob e(entrySize, 0);
	test::put32(e, 0, personality);
	std::uint32_t sum = 0;
	for (std::size_t i = 0; i < 0x80; i += 2) {
		std::uint32_t v = (i * 37 + level) & 0xFFFF;
		test::put16(e, 8 + i, v);
		sum += v;
	}
	test::put16(e, 6, sum & 0xFFFF);
	e[0x88 + 4] = level;
	test::put16(e, 0x88 + 6, 20);
	test::put16(e, 0x88 + 8, 23);
	for (std::size_t k = 0; k < 5; ++k)
		test::put16(e, 0x88 + 0x0A + 2 * k, static_cast<std::uint32_t>(10 + k));
	crypt(e, 8, 0x80, sum & 0xFFFF);
	crypt(e, 0x88, 0x64, personality);
	return e;
}

// Writes block `id` of `half`'s footer and CRC, with `first` and `second` as the footer's first two words.
inline void seal(Blob &chip, std::size_t half, std::size_t id, std::uint32_t first,
				 std::uint32_t second = 1) {
	std::size_t base = half * saveHalfSize + saveBlockOffset[id], at = base + saveBlockSize[id] - saveFooterSize;
	test::put32(chip, at, first);
	test::put32(chip, at + 4, second);
	test::put32(chip, at + 8, static_cast<std::uint32_t>(saveBlockSize[id]));
	test::put32(chip, at + 12, formats::saveFooterMagic);
	test::put16(chip, at + 16, static_cast<std::uint32_t>(id));
	auto data = rom::Bytes(chip).subspan(base, saveBlockSize[id] - saveFooterSize);
	test::put16(chip, at + 18, formats::saveCrc16(data));
}

inline void fillHalf(Blob &chip, std::size_t half, std::uint32_t money, std::uint32_t first) {
	std::size_t b = half * saveHalfSize;
	std::fill(chip.begin() + static_cast<std::ptrdiff_t>(b), chip.begin() + static_cast<std::ptrdiff_t>(b + saveHalfSize),
	          0);
	for (std::size_t i = 0; i < 7; ++i)
		test::put16(chip, b + 0x68 + 2 * i, static_cast<std::uint32_t>(0x120 + i));
	test::put16(chip, b + 0x68 + 14, 0xFFFF);
	test::put32(chip, b + 0x78, 0x12345678);
	test::put32(chip, b + 0x7C, money);
	test::put16(chip, b + 0x8A, 12);  // play time 12:34:56
	chip[b + 0x8C] = 34;
	chip[b + 0x8D] = 56;
	chip[b + 0x132C + 49] = 0x08;  // species 396 caught
	chip[b + 0x136C + 49] = 0x0C;  // 396 and 395 seen
	chip[b + 0x136C] = 0x01;       // and 1
	chip[b + 0x80] = 1;
	chip[b + 0x82] = 0x05;
	test::put16(chip, b + 0x12E8, 2);
	chip[b + 0x8073] = 77;  // a repel's steps left
	chip[b + 0x2811] = 0xFE;  // 727's byte, bit 0 clear
	for (std::size_t i = 0; i < 3; ++i)
		test::put16(chip, b + 0x27E8 + 2 * i, static_cast<std::uint32_t>(0x12C + i));
	test::put16(chip, b + 0x27E8 + 6, 0xFFFF);
	test::put32(chip, b + 0x9C, 2);
	Blob e0 = entry(0x8F5A81AF, 6), e1 = entry(0x00000001, 40);
	std::copy(e0.begin(), e0.end(), chip.begin() + static_cast<std::ptrdiff_t>(b + 0xA0));
	std::copy(e1.begin(), e1.end(), chip.begin() + static_cast<std::ptrdiff_t>(b + 0xA0 + entrySize));
	test::put32(chip, b + 0x1280, 342);
	test::put32(chip, b + 0x1290, 1);  // the location record's facing: not what the game continues with
	chip[b + 0x2865] = 3;
	test::put16(chip, b + 0x287E, 118);
	test::put16(chip, b + 0x2882, 854);
	test::put16(chip, b + 0xDAC, 0x1111);          // variable 0x4000
	test::put16(chip, b + 0xDAC + 0x23E, 0xBEEF);  // variable 0x411F
	chip[b + 0xFEC] = 0x03;                          // flags 0 and 1: flag 0 still reads clear
	chip[b + 0xFEC + 363] = 0x80;                    // flag 2911
	test::put32(chip, b + 0x630, 17 | 21u << 16);            // Items: 21 of item 17
	test::put32(chip, b + 0x630 + 8, 17 | 4u << 16);         // a gap at slot 1, then 4 more
	test::put32(chip, b + 0x630 + 0x51C, 17 | 3u << 16);     // Medicine
	test::put32(chip, b + 0x630 + 0x294, 428 | 1u << 16);    // Key Items
	test::put32(chip, b + 0x630 + 0x6F8 + 4 * 29, 55 | 9u << 16);  // Battle Items' last slot
	test::put32(chip, b + 0x9C38, 0x800);                // friend entry 0 in use
	test::put32(chip, b + 0x9C38 + 12 * 31, 0xFFFFE7FF);  // entry 31 not: bits 11 and 12 clear
	test::put32(chip, b + 0x9C38 + 12 * 5, 0x1000);      // entry 5 in use
	seal(chip, half, 0, first);
	seal(chip, half, 1, first);
}

// The game's first save: the upper half written, the lower all 0xFF.
inline Blob chip() {
	Blob c(formats::saveChipSize, 0xFF);
	fillHalf(c, 1, 3500, 1);
	return c;
}

}  // namespace pt::test::save
