#include "apps/menu_window.h"

#include <algorithm>
#include <span>
#include <string>

#include "apps/menu_draw.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

Result<std::array<std::uint16_t, 16>> colorsOf(const fs::Tree &tree, const char *archive, std::size_t n) {
	auto a = tree.archive(archive);
	auto bytes = a ? a->member(n) : std::unexpected(a.error());
	auto palettes = bytes ? formats::g2d::readPalettes(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!palettes || palettes->colors.size() < 16) {
		return std::unexpected(Error{std::string(archive) + " member " + std::to_string(n) + ": " +
									 (palettes ? "fewer than 16 colours" : palettes.error().message)});
	}
	std::array<std::uint16_t, 16> out{};
	std::copy_n(palettes->colors.begin(), 16, out.begin());
	return out;
}

void letters(render::Picture &out, const formats::Font &font, const MenuArt &art, std::span<const std::uint16_t> codes,
			 std::int64_t x, std::int64_t y) {
	writeLetters(out, font, codes, x, y, art.windowColors[1], art.windowColors[2]);
}

}  // namespace

Result<MenuArt> readMenuArt(const fs::Tree &tree, MenuStyle style) {
	const bool list = style == MenuStyle::List;
	auto a = tree.archive("graphic/pl_winframe.narc");
	auto bytes = a ? a->member(list ? 1 : 0) : std::unexpected(a.error());
	auto tiles = bytes ? formats::g2d::readTiles(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!tiles) {
		return std::unexpected(Error{"the menu frame's tiles: " + tiles.error().message});
	}
	if (tiles->count() < 9) {
		return std::unexpected(Error{"the menu frame's tiles: " + std::to_string(tiles->count()) + ", not 9"});
	}
	auto frame = colorsOf(tree, "graphic/pl_winframe.narc", 24);
	auto window = frame ? colorsOf(tree, "graphic/pl_font.narc", list ? 7 : 6) : std::unexpected(frame.error());
	if (!window) {
		return std::unexpected(window.error());
	}
	return MenuArt{std::move(*tiles), *frame, *window};
}

render::Picture menuWindow(const MenuArt &art, std::uint32_t columns, std::uint32_t rows) {
	const std::uint32_t across = columns + 2, down = rows + 2;
	render::Picture out{{across * 8, down * 8}, std::vector<std::uint8_t>(std::size_t{across} * 8 * down * 8 * 4, 0)};
	for (std::uint32_t r = 0; r < down; ++r) {
		for (std::uint32_t c = 0; c < across; ++c) {
			// Tiles 0-2 along the top, 3 and 5 on the sides, 6-8 along the bottom; inside, the window's colour 15.
			const std::uint32_t row = r == 0 ? 0 : r + 1 == down ? 2 : 1;
			const std::uint32_t column = c == 0 ? 0 : c + 1 == across ? 2 : 1;
			const bool inside = row == 1 && column == 1;
			for (unsigned y = 0; y < 8; ++y) {
				for (unsigned x = 0; x < 8; ++x) {
					const std::uint8_t v = inside ? 0 : art.frame.pixel(row * 3 + column, x, y);
					if (inside) {
						putPixel15(out, c * 8 + x, r * 8 + y, art.windowColors[15]);
					} else if (v != 0) {
						putPixel15(out, c * 8 + x, r * 8 + y, art.frameColors[v]);
					}
				}
			}
		}
	}
	return out;
}

render::Picture yesNoPicture(const MenuArt &art, const formats::Font &font, const std::vector<std::uint16_t> &yes,
							 const std::vector<std::uint16_t> &no, std::uint8_t cursor, std::uint32_t columns) {
	render::Picture out = menuWindow(art, columns, 4);
	letters(out, font, art, yes, 8 + 8, 8 + 0);
	letters(out, font, art, no, 8 + 8, 8 + 16);
	letters(out, font, art, std::array{kMenuCursor}, 8, 8 + 16 * std::int64_t{cursor > 0});
	return out;
}

}  // namespace pt::apps
