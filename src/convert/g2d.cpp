#include "convert/g2d.h"

#include <array>
#include <string>

namespace pt::convert {

namespace {

using formats::Image;
using formats::g2d::Palettes;
using formats::g2d::Tiles;

std::unexpected<rom::Error> fail(std::string what) { return std::unexpected(rom::Error{std::move(what)}); }

Image blank(std::uint32_t width, std::uint32_t height) {
	Image image{width, height, {}};
	image.rgba.assign(std::size_t{width} * height * 4, 0);
	return image;
}

// Colour `index` of row `row` (4-bit) or of the whole table (8-bit). Index 0 stays transparent; an index past the
// colours is drawn magenta, so a wrong palette shows instead of failing.
void put(Image &image, std::uint32_t x, std::uint32_t y, const Palettes &palettes, unsigned bits, unsigned row,
		 std::uint8_t index) {
	if (index == 0 || x >= image.width || y >= image.height) {
		return;
	}
	const std::size_t at = bits == 4 ? std::size_t{row} * 16 + index : index;
	const std::array<std::uint8_t, 4> rgba =
		at < palettes.colors.size() ? formats::color(palettes.colors[at]) : std::array<std::uint8_t, 4>{255, 0, 255, 255};
	const std::size_t o = (std::size_t{y} * image.width + x) * 4;
	for (int k = 0; k < 4; ++k) {
		image.rgba[o + static_cast<std::size_t>(k)] = rgba[static_cast<std::size_t>(k)];
	}
}

// A pixel at a byte offset into the tile data, counted in 32-byte units, for 4- or 8-bit tiles.
std::uint8_t pixelAt(const Tiles &tiles, std::size_t unit, unsigned bits, unsigned x, unsigned y) {
	const std::size_t at = unit * 32;
	const std::size_t size = bits == 4 ? 32 : 64;
	if (at + size > tiles.data.size()) {
		return 0;
	}
	if (bits == 8) {
		return tiles.data[at + y * 8 + x];
	}
	const std::uint8_t pair = tiles.data[at + y * 4 + x / 2];
	return static_cast<std::uint8_t>((x & 1) != 0 ? pair >> 4 : pair & 0xF);
}

}  // namespace

rom::Result<Image> tilesImage(const Tiles &tiles, const Palettes &palettes, unsigned palette) {
	if (tiles.size) {
		const std::uint32_t w = tiles.size->width * 8u, h = tiles.size->height * 8u;
		if (w == 0 || h == 0 || w > kLargestG2d || h > kLargestG2d) {
			return fail("tiles image of " + std::to_string(w) + " x " + std::to_string(h));
		}
		Image image = blank(w, h);
		for (std::uint32_t y = 0; y < h; ++y)
			for (std::uint32_t x = 0; x < w; ++x)
				put(image, x, y, palettes, tiles.bits, palette, tiles.imagePixel(x, y));
		return image;
	}
	const std::size_t count = tiles.count();
	const std::uint32_t across = 16, down = static_cast<std::uint32_t>((count + across - 1) / across);
	if (count == 0 || down * 8 > kLargestG2d) {
		return fail("tile sheet of " + std::to_string(count) + " tiles");
	}
	Image image = blank(across * 8, down * 8);
	for (std::size_t t = 0; t < count; ++t)
		for (unsigned y = 0; y < 8; ++y)
			for (unsigned x = 0; x < 8; ++x)
				put(image, static_cast<std::uint32_t>(t % across * 8 + x), static_cast<std::uint32_t>(t / across * 8 + y),
					palettes, tiles.bits, palette, tiles.pixel(t, x, y));
	return image;
}

rom::Result<Image> screenImage(const formats::g2d::Screen &screen, const Tiles &tiles, const Palettes &palettes) {
	if (screen.width == 0 || screen.height == 0 || screen.width > kLargestG2d || screen.height > kLargestG2d) {
		return fail("screen of " + std::to_string(screen.width) + " x " + std::to_string(screen.height));
	}
	Image image = blank(screen.width, screen.height);
	for (unsigned ty = 0; ty < screen.height / 8u; ++ty)
		for (unsigned tx = 0; tx < screen.width / 8u; ++tx) {
			const formats::g2d::ScreenEntry &e = screen.at(tx, ty);
			for (unsigned y = 0; y < 8; ++y)
				for (unsigned x = 0; x < 8; ++x) {
					const std::uint8_t index = tiles.pixel(e.tile, e.flipX ? 7 - x : x, e.flipY ? 7 - y : y);
					put(image, tx * 8 + x, ty * 8 + y, palettes, tiles.bits, e.palette, index);
				}
		}
	return image;
}

rom::Result<Image> cellImage(const formats::g2d::Cells &cells, std::size_t cell, const Tiles &tiles,
							 const Palettes &palettes, CellView view) {
	if (cell >= cells.cells.size()) {
		return fail("no cell " + std::to_string(cell) + " of " + std::to_string(cells.cells.size()));
	}
	if (view.half == 0 || view.half * 2 > kLargestG2d) {
		return fail("cell view size");
	}
	const formats::g2d::Cell &c = cells.cells[cell];
	Image image = blank(view.half * 2, view.half * 2);
	const std::size_t base = c.tilesOffset.value_or(0) / 32;
	// Later entries lie under earlier ones, as the console draws sprites.
	for (auto it = c.oam.rbegin(); it != c.oam.rend(); ++it) {
		const formats::g2d::Oam &o = *it;
		const unsigned bits = o.bits8 ? 8 : 4, units = bits / 4;
		const unsigned tw = o.width() / 8, th = o.height() / 8;
		const std::size_t first = base + std::size_t{o.tile} * (cells.tileStep() / 32);
		for (unsigned ty = 0; ty < th; ++ty)
			for (unsigned tx = 0; tx < tw; ++tx) {
				// One-dimensional mapping: a sprite's tiles one after another; else rows of 32 tiles (graphics-2d.md).
				const std::size_t unit = tiles.size ? first + std::size_t{ty} * 32 + tx * units
													: first + (std::size_t{ty} * tw + tx) * units;
				for (unsigned y = 0; y < 8; ++y)
					for (unsigned x = 0; x < 8; ++x) {
						const unsigned px = tx * 8 + x, py = ty * 8 + y;
						const std::uint8_t index = pixelAt(tiles, unit, bits, x, y);
						const std::int64_t dx = std::int64_t{view.half} + view.dx + o.x +
												(o.flipX ? std::int64_t{o.width()} - 1 - px : px);
						const std::int64_t dy = std::int64_t{view.half} + view.dy + o.y +
												(o.flipY ? std::int64_t{o.height()} - 1 - py : py);
						if (dx >= 0 && dy >= 0) {
							put(image, static_cast<std::uint32_t>(dx), static_cast<std::uint32_t>(dy), palettes, bits,
								o.palette, index);
						}
					}
			}
	}
	return image;
}

}  // namespace pt::convert
