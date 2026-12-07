#include "apps/menu_draw.h"

#include <algorithm>

#include "convert/g2d.h"

namespace pt::apps {

std::array<std::uint8_t, 4> rgbaOf15(std::uint16_t c) {
	const auto five = [&](int shift) { return static_cast<std::uint8_t>((c >> shift & 31) << 3 | (c >> shift & 31) >> 2); };
	return {five(0), five(5), five(10), 255};
}

std::vector<std::uint16_t> characters(const formats::Message &message) {
	std::vector<std::uint16_t> out;
	for (const formats::Token &t : message.tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.push_back(t.code);
		}
	}
	return out;
}

void putPixel15(render::Picture &out, std::int64_t x, std::int64_t y, std::uint16_t color) {
	if (x >= 0 && y >= 0 && x < out.extent.width && y < out.extent.height) {
		std::ranges::copy(rgbaOf15(color), out.rgba.begin() + static_cast<std::ptrdiff_t>((static_cast<std::size_t>(y) * out.extent.width +
																						 static_cast<std::size_t>(x)) * 4));
	}
}

std::int64_t writeLetters(render::Picture &out, const formats::Font &font, std::span<const std::uint16_t> codes,
						  std::int64_t x, std::int64_t y, std::uint16_t ink, std::uint16_t shadow) {
	for (const std::uint16_t code : codes) {
		if (code < 1 || code > font.glyphs.size()) {
			continue;
		}
		const std::size_t g = code - 1u;
		for (int gy = 0; gy < formats::Font::cell; ++gy) {
			for (int gx = 0; gx < formats::Font::cell; ++gx) {
				const std::uint8_t v = font.glyphs[g][static_cast<std::size_t>(gy * formats::Font::cell + gx)];
				if (v == 1 || v == 2) {
					putPixel15(out, x + gx, y + gy, v == 1 ? ink : shadow);
				}
			}
		}
		x += g < font.widths.size() ? font.widths[g] : formats::Font::cell;
	}
	return x;
}

std::int64_t lettersWidth(const formats::Font &font, std::span<const std::uint16_t> codes) {
	std::int64_t w = 0;
	for (const std::uint16_t code : codes) {
		if (code >= 1 && code <= font.glyphs.size()) {
			w += code - 1u < font.widths.size() ? font.widths[code - 1u] : formats::Font::cell;
		}
	}
	return w;
}

void drawCellAt(render::Picture &out, const formats::g2d::Cells &cells, std::size_t cell, const formats::g2d::Tiles &tiles,
				const formats::g2d::Palettes &colors, std::int32_t cx, std::int32_t cy) {
	constexpr std::uint32_t half = 128;  // a cell reaches no further than 128 pixels from its centre
	auto image = convert::cellImage(cells, cell, tiles, colors, {.half = half});
	if (!image) {
		return;
	}
	for (std::uint32_t y = 0; y < image->height; ++y) {
		for (std::uint32_t x = 0; x < image->width; ++x) {
			const std::size_t i = (std::size_t{y} * image->width + x) * 4;
			const std::int64_t px = std::int64_t{cx} - half + x, py = std::int64_t{cy} - half + y;
			if (image->rgba[i + 3] == 0 || px < 0 || py < 0 || px >= out.extent.width || py >= out.extent.height) {
				continue;
			}
			std::copy_n(image->rgba.begin() + static_cast<std::ptrdiff_t>(i), 4,
						out.rgba.begin() + static_cast<std::ptrdiff_t>((py * out.extent.width + px) * 4));
		}
	}
}

void drawLayer(render::Picture &out, const formats::g2d::Screen &screen, const formats::g2d::Tiles &tiles,
			   std::span<const std::uint16_t> colors) {
	const unsigned columns = std::min<unsigned>(screen.width / 8, out.extent.width / 8);
	const unsigned rows = std::min<unsigned>(screen.height / 8, out.extent.height / 8);
	for (unsigned ty = 0; ty < rows; ++ty) {
		for (unsigned tx = 0; tx < columns; ++tx) {
			const formats::g2d::ScreenEntry &e = screen.at(tx, ty);
			if (e.tile >= tiles.count()) {
				continue;
			}
			for (unsigned y = 0; y < 8; ++y) {
				for (unsigned x = 0; x < 8; ++x) {
					const std::uint8_t v = tiles.pixel(e.tile, e.flipX ? 7 - x : x, e.flipY ? 7 - y : y);
					const std::size_t c = std::size_t{e.palette} * 16 + v;
					if (v != 0 && c < colors.size()) {
						putPixel15(out, tx * 8 + x, ty * 8 + y, colors[c]);
					}
				}
			}
		}
	}
}

}  // namespace pt::apps
