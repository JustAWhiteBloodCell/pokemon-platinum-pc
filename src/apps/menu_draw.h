#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "formats/g2d.h"
#include "formats/text.h"
#include "render/types.h"

// Drawing a menu screen's pieces into a 256 x 192 picture: colours, letters, sprites' cells and background layers.
namespace pt::apps {

// A 15-bit colour as opaque RGBA, each 5 bits widened to 8.
[[nodiscard]] std::array<std::uint8_t, 4> rgbaOf15(std::uint16_t color);

// A message's character codes, without its commands.
[[nodiscard]] std::vector<std::uint16_t> characters(const formats::Message &message);

// One pixel in a 15-bit colour; nothing outside the picture.
void putPixel15(render::Picture &out, std::int64_t x, std::int64_t y, std::uint16_t color);

// The font's letters from (x, y), its colour 1 in `ink` and 2 in `shadow`. Returns the x after the last letter.
std::int64_t writeLetters(render::Picture &out, const formats::Font &font, std::span<const std::uint16_t> codes,
						  std::int64_t x, std::int64_t y, std::uint16_t ink, std::uint16_t shadow);
// The width of the letters in the font.
[[nodiscard]] std::int64_t lettersWidth(const formats::Font &font, std::span<const std::uint16_t> codes);

// A cell's opaque pixels with its centre at (cx, cy), in `colors` (each OAM entry's colour row as stored). A cell whose
// tiles are short leaves its pixels as they were.
void drawCellAt(render::Picture &out, const formats::g2d::Cells &cells, std::size_t cell, const formats::g2d::Tiles &tiles,
				const formats::g2d::Palettes &colors, std::int32_t cx, std::int32_t cy);

// A text screen's tiles over the picture, each in its entry's colour row of `colors`, colour 0 clear. Tiles that the
// set does not hold are clear.
void drawLayer(render::Picture &out, const formats::g2d::Screen &screen, const formats::g2d::Tiles &tiles,
			   std::span<const std::uint16_t> colors);

}  // namespace pt::apps
