#include "apps/menu_draw.h"

#include <algorithm>

#include "convert/g2d.h"

namespace pt::apps {

std::array<std::uint8_t, 4> rgbaOf15(std::uint16_t c) {
	const auto channel = [&](unsigned n) { return widen5(c >> (n * kChannelBits) & kChannelMask); };
	return {channel(0), channel(1), channel(2), render::kOpaque};
}

render::Picture blackScreen() {
	render::Picture out{{kScreenWidth, kScreenHeight},
						std::vector<std::uint8_t>(std::size_t{kScreenWidth} * kScreenHeight * render::kRgbaBytes, 0)};
	for (std::size_t i = render::kAlpha; i < out.rgba.size(); i += render::kRgbaBytes) {
		out.rgba[i] = render::kOpaque;
	}
	return out;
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

std::vector<std::uint16_t> numberCodes(std::uint32_t n, std::size_t width) {
	constexpr std::uint32_t kBase = 10;
	std::vector<std::uint16_t> out;
	do {
		out.insert(out.begin(), static_cast<std::uint16_t>(kDigitZero + n % kBase));
		n /= kBase;
	} while (n != 0);
	while (out.size() < width) {
		out.insert(out.begin(), kDigitZero);
	}
	return out;
}

void putPixel15(render::Picture &out, std::int64_t x, std::int64_t y, std::uint16_t color) {
	if (x >= 0 && y >= 0 && x < out.extent.width && y < out.extent.height) {
		std::ranges::copy(rgbaOf15(color), out.rgba.begin() + static_cast<std::ptrdiff_t>((static_cast<std::size_t>(y) * out.extent.width +
																						 static_cast<std::size_t>(x)) * render::kRgbaBytes));
	}
}

void pasteOpaque(render::Picture &out, std::span<const std::uint8_t> rgba, std::uint32_t width, std::uint32_t height,
				 std::int64_t x0, std::int64_t y0) {
	for (std::uint32_t y = 0; y < height; ++y) {
		for (std::uint32_t x = 0; x < width; ++x) {
			const std::size_t from = (std::size_t{y} * width + x) * render::kRgbaBytes;
			const std::int64_t tx = x0 + x, ty = y0 + y;
			if (from + render::kAlpha >= rgba.size() || rgba[from + render::kAlpha] == 0 || tx < 0 || ty < 0 ||
				tx >= out.extent.width || ty >= out.extent.height) {
				continue;
			}
			const std::size_t to = (static_cast<std::size_t>(ty) * out.extent.width + static_cast<std::size_t>(tx)) * render::kRgbaBytes;
			std::copy_n(rgba.begin() + static_cast<std::ptrdiff_t>(from), render::kRgbaBytes,
						out.rgba.begin() + static_cast<std::ptrdiff_t>(to));
		}
	}
}

void pasteOpaque(render::Picture &out, const render::Picture &in, std::int64_t x0, std::int64_t y0) {
	pasteOpaque(out, in.rgba, in.extent.width, in.extent.height, x0, y0);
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
	pasteOpaque(out, image->rgba, image->width, image->height, std::int64_t{cx} - half, std::int64_t{cy} - half);
}

void drawLayer(render::Picture &out, const formats::g2d::Screen &screen, const formats::g2d::Tiles &tiles,
			   std::span<const std::uint16_t> colors, unsigned scrollX) {
	const unsigned skipped = scrollX / kTileSize;
	const unsigned columns =
		std::min<unsigned>(screen.width / kTileSize > skipped ? screen.width / kTileSize - skipped : 0,
						   out.extent.width / kTileSize);
	const unsigned rows = std::min<unsigned>(screen.height / kTileSize, out.extent.height / kTileSize);
	for (unsigned ty = 0; ty < rows; ++ty) {
		for (unsigned tx = 0; tx < columns; ++tx) {
			const formats::g2d::ScreenEntry &e = screen.at(tx + skipped, ty);
			if (e.tile >= tiles.count()) {
				continue;
			}
			for (unsigned y = 0; y < kTileSize; ++y) {
				for (unsigned x = 0; x < kTileSize; ++x) {
					const std::uint8_t v = tiles.pixel(e.tile, e.flipX ? kTileSize - 1 - x : x, e.flipY ? kTileSize - 1 - y : y);
					const std::size_t c = std::size_t{e.palette} * kRowColors + v;
					if (v != 0 && c < colors.size()) {
						putPixel15(out, tx * kTileSize + x, ty * kTileSize + y, colors[c]);
					}
				}
			}
		}
	}
}

std::vector<std::uint16_t> characters(const formats::Message &message,
									  std::span<const std::vector<std::uint16_t>> buffers) {
	constexpr unsigned kBufferGroup = 0x01, kGroupShift = 8;
	std::vector<std::uint16_t> out;
	for (const formats::Token &t : message.tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.push_back(t.code);
		} else if (t.kind == formats::Token::Kind::Command && t.code >> kGroupShift == kBufferGroup &&
				   !t.params.empty() && t.params[0] < buffers.size()) {
			const auto &words = buffers[t.params[0]];
			out.insert(out.end(), words.begin(), words.end());
		}
	}
	return out;
}

std::size_t cellAfter(const formats::g2d::Sequence &sequence, std::uint32_t frames) {
	constexpr std::uint32_t kLoop = 2, kLoopBack = 4;
	std::uint32_t total = 0;
	for (const formats::g2d::Frame &f : sequence.frames) {
		total += f.duration;
	}
	if (total == 0) {
		return sequence.frames.front().element.cell;
	}
	if (sequence.mode == kLoop || sequence.mode == kLoopBack) {
		frames %= total;
	}
	for (const formats::g2d::Frame &f : sequence.frames) {
		if (frames < f.duration) {
			return f.element.cell;
		}
		frames -= f.duration;
	}
	return sequence.frames.back().element.cell;
}

void darken(render::Picture &out, std::uint32_t level) {
	if (level == 0) {
		return;
	}
	for (std::size_t i = 0; i < out.rgba.size(); i += render::kRgbaBytes) {
		for (std::size_t c = 0; c < render::kColorChannels; ++c) {
			const unsigned v = narrow8(out.rgba[i + c]);
			out.rgba[i + c] = widen5(static_cast<std::uint8_t>(v - ((v * std::min(level, std::uint32_t{kBlendFull})) >> 4)));
		}
	}
}

}  // namespace pt::apps
