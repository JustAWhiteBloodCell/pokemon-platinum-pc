#pragma once

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "rom/bytes.h"
#include "rom/rom.h"

// The 2D formats: tiles, palettes, screens, cells and cell animations, and the scrambling of sprite tiles
// (docs/re/graphics-2d.md). Each reader takes a whole file, already decompressed, and copies what it keeps.
namespace pt::formats::g2d {

using rom::Bytes;
using rom::Error;
using rom::Result;

struct Size {
	std::uint16_t width = 0, height = 0;  // in tiles
};

struct Tiles {
	std::uint8_t bits = 4;           // 4 or 8 bits a pixel
	std::optional<Size> size;        // absent for tiles that cells pick by index
	bool rows = false;               // stored row by row across the image, not tile by tile
	std::uint32_t mapping = 0;
	std::uint32_t layout = 0;        // the raw layout word: 0, 1 (rows) or 0x100
	std::vector<std::uint8_t> data;  // whole tiles: 32 or 64 bytes each

	std::size_t tileBytes() const { return bits == 4 ? 32 : 64; }
	std::size_t count() const { return data.size() / tileBytes(); }
	// One pixel's colour index. A tile index past the data reads 0, transparent.
	std::uint8_t pixel(std::size_t tile, unsigned x, unsigned y) const;
	// A pixel of a whole image with given sizes, either layout. 0 outside.
	std::uint8_t imagePixel(unsigned x, unsigned y) const;
};

struct Palettes {
	std::uint8_t bits = 4;
	bool extended = false;
	std::vector<std::uint16_t> colors;  // 15-bit colours, in rows of 16
	std::vector<std::uint16_t> slots;   // from PMCP: the hardware slot of each palette in the file; empty if none
};

// One entry of a screen, widened from one byte for the kind that stores bytes.
struct ScreenEntry {
	std::uint16_t tile = 0;
	bool flipX = false, flipY = false;
	std::uint8_t palette = 0;
};

struct Screen {
	std::uint16_t width = 0, height = 0;  // in pixels
	std::uint32_t kind = 0;
	std::vector<ScreenEntry> entries;  // as stored

	static constexpr std::uint32_t kindBytes = 0x10001;
	static constexpr std::uint32_t kindAffine = 0x20002;
	// The entry for the tile at (x, y), with 32 x 32 blocks for wide text screens (graphics-2d.md, Screens).
	const ScreenEntry &at(unsigned x, unsigned y) const;
};

// One OAM entry: the console's three sprite attribute words, split.
struct Oam {
	std::int16_t x = 0, y = 0;  // from the cell's centre
	std::uint8_t shape = 0, size = 0;
	bool affine = false, doubleSize = false, flipX = false, flipY = false, bits8 = false;
	std::uint16_t tile = 0;
	std::uint8_t palette = 0, priority = 0;

	unsigned width() const;   // in pixels
	unsigned height() const;
};

struct Bounds {
	std::int16_t xMax = 0, yMax = 0, xMin = 0, yMin = 0;
};

struct Cell {
	std::uint16_t attributes = 0;
	std::vector<Oam> oam;
	std::optional<Bounds> bounds;
	std::optional<std::uint32_t> tilesOffset;  // from the VRAM transfer part: where its tiles start, in bytes
};

struct Cells {
	std::uint32_t mapping = 0;  // tile index step: 32 bytes << mapping (graphics-2d.md)
	std::vector<Cell> cells;
	std::size_t tileStep() const { return std::size_t{32} << mapping; }
};

struct Element {
	std::uint16_t cell = 0;
	std::uint16_t rotation = 0;
	std::int32_t scaleX = 0, scaleY = 0;
	std::int16_t x = 0, y = 0;
};

struct Frame {
	Element element;
	std::uint16_t duration = 0;
};

struct Sequence {
	std::uint16_t loop = 0;
	std::uint16_t kind = 0;  // 0: index only, 1: with rotation and scale, 2: with position
	std::uint32_t mode = 0;
	std::vector<Frame> frames;
};

struct Animations {
	std::vector<Sequence> sequences;
};

[[nodiscard]] Result<Tiles> readTiles(Bytes file);
[[nodiscard]] Result<Palettes> readPalettes(Bytes file);
[[nodiscard]] Result<Screen> readScreen(Bytes file);
[[nodiscard]] Result<Cells> readCells(Bytes file);
[[nodiscard]] Result<Animations> readAnimations(Bytes file);

// The tag of a 2D file, if it carries one of the five.
enum class Kind { Tiles, Palettes, Screen, Cells, Animations };
std::optional<Kind> kindOf(Bytes file);

// Battle and trainer sprites: undoes the 16-bit key over the pixel data. `backward` for the key that starts at the last
// word (the leftover archives). Refuses tiles that are not 4 bits stored row by row.
[[nodiscard]] Result<Tiles> unscramble(Tiles tiles, bool backward);

// Whether an archive's tiles stored row by row are scrambled, and in which direction; nothing if they are not.
std::optional<bool> scrambledBackward(std::string_view archivePath);

}  // namespace pt::formats::g2d
