#include "apps/field_menu.h"

#include <algorithm>
#include <optional>
#include <string>

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

std::array<std::uint8_t, 4> rgba(std::uint16_t c) {
	const auto five = [&](int shift) { return static_cast<std::uint8_t>((c >> shift & 31) << 3 | (c >> shift & 31) >> 2); };
	return {five(0), five(5), five(10), 255};
}

void put(render::Picture &out, std::int64_t x, std::int64_t y, const std::array<std::uint8_t, 4> &c) {
	if (x >= 0 && y >= 0 && x < out.extent.width && y < out.extent.height) {
		std::ranges::copy(c, out.rgba.begin() + static_cast<std::ptrdiff_t>((static_cast<std::size_t>(y) * out.extent.width +
																			   static_cast<std::size_t>(x)) * 4));
	}
}

// Font 0's ink 1 and shadow 2 in the window's colours, over what is there.
void write(render::Picture &out, const formats::Font &font, const MenuArt &art, const std::vector<std::uint16_t> &codes,
		   std::int64_t x, std::int64_t y) {
	for (const std::uint16_t code : codes) {
		if (code < 1 || code > font.glyphs.size()) {
			continue;
		}
		const std::size_t g = code - 1u;
		for (int gy = 0; gy < formats::Font::cell; ++gy) {
			for (int gx = 0; gx < formats::Font::cell; ++gx) {
				const std::uint8_t v = font.glyphs[g][static_cast<std::size_t>(gy * formats::Font::cell + gx)];
				if (v == 1 || v == 2) {
					put(out, x + gx, y + gy, rgba(art.windowColors[v]));
				}
			}
		}
		x += g < font.widths.size() ? font.widths[g] : formats::Font::cell;
	}
}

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

}  // namespace

Result<MenuArt> readMenuArt(const fs::Tree &tree) {
	auto a = tree.archive("graphic/pl_winframe.narc");
	auto bytes = a ? a->member(0) : std::unexpected(a.error());
	auto tiles = bytes ? formats::g2d::readTiles(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!tiles) {
		return std::unexpected(Error{"the menu frame's tiles: " + tiles.error().message});
	}
	if (tiles->count() < 9) {
		return std::unexpected(Error{"the menu frame's tiles: " + std::to_string(tiles->count()) + ", not 9"});
	}
	auto frame = colorsOf(tree, "graphic/pl_winframe.narc", 24);
	auto window = frame ? colorsOf(tree, "graphic/pl_font.narc", 6) : std::unexpected(frame.error());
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
						put(out, c * 8 + x, r * 8 + y, rgba(art.windowColors[15]));
					} else if (v != 0) {
						put(out, c * 8 + x, r * 8 + y, rgba(art.frameColors[v]));
					}
				}
			}
		}
	}
	return out;
}

Result<BoardArt> readBoardArt(const fs::Tree &tree) {
	auto a = tree.archive("graphic/field_board.narc");
	auto tiles = a ? a->member(0) : std::unexpected(a.error());
	auto frame = tiles ? formats::g2d::readTiles(*tiles) : std::unexpected(Error{tiles.error().message});
	auto colors = a ? a->member(1) : std::unexpected(a.error());
	auto palettes = colors ? formats::g2d::readPalettes(*colors) : std::unexpected(Error{colors.error().message});
	if (!frame || !palettes) {
		return std::unexpected(Error{"the signboard's art: " + (!frame ? frame.error().message : palettes.error().message)});
	}
	if (frame->count() < 18 || palettes->colors.size() < 48) {
		return std::unexpected(Error{"the signboard's art: fewer than 18 frame tiles or 3 styles' colours"});
	}
	return BoardArt{std::move(*frame), std::move(palettes->colors)};
}

Result<formats::g2d::Tiles> readBoardPicture(const fs::Tree &tree, std::uint8_t style, std::uint16_t picture) {
	if (style > 1) {
		return std::unexpected(Error{"a signboard of style " + std::to_string(style) + " has no picture"});
	}
	const std::size_t member = std::size_t{picture} + (style == 0 ? 33u : 2u);
	auto a = tree.archive("graphic/field_board.narc");
	auto bytes = a ? a->member(member) : std::unexpected(a.error());
	auto tiles = bytes ? formats::g2d::readTiles(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!tiles || tiles->count() < 24) {
		return std::unexpected(Error{"the signboard's picture, member " + std::to_string(member) + ": " +
									 (tiles ? "fewer than 24 tiles" : tiles.error().message)});
	}
	return tiles;
}

render::Picture boardPicture(const BoardArt &art, const formats::g2d::Tiles *picture, std::uint8_t style,
							 const render::Picture &text, const MessageArt &textArt) {
	render::Picture out{{256, 48}, std::vector<std::uint8_t>(std::size_t{256} * 48 * 4, 0)};
	const std::size_t row = std::min<std::size_t>(style, art.colors.size() / 16 - 1) * 16;
	const auto color = [&](std::uint8_t v) { return rgba(art.colors[row + v]); };
	const bool pictured = style < 2;
	const std::uint32_t window = pictured ? 9 : 2;
	for (std::uint32_t r = 0; r < 6; ++r) {
		for (std::uint32_t c = 0; c < 32; ++c) {
			// The frame's tiles as the game lays them (field-menus.md, Signboard): 0-5 along the top, 6-11 down the
			// sides, 12-17 along the bottom, each band's third tile repeated; 8 between the picture and the text.
			const formats::g2d::Tiles *tiles = &art.frame;
			std::optional<std::size_t> tile;
			const std::size_t band = r == 0 ? 0 : r == 5 ? 12 : 6;
			if (c < 2) {
				tile = band + c;
			} else if (c >= 29) {
				tile = band + 3 + (c - 29);
			} else if (band != 6) {
				tile = band + 2;
			} else if (pictured && c < 8) {
				tiles = picture;
				tile = (r - 1) * 6 + (c - 2);
			} else if (pictured && c == 8) {
				tile = 8;
			}
			for (unsigned y = 0; y < 8; ++y) {
				for (unsigned x = 0; x < 8; ++x) {
					if (!tile) {
						put(out, c * 8 + x, r * 8 + y, color(15));
					} else if (tiles != nullptr) {
						if (const std::uint8_t v = tiles->pixel(*tile, x, y); v != 0) {
							put(out, c * 8 + x, r * 8 + y, color(v));
						}
					}
				}
			}
		}
	}
	// The letters: messagePicture's window starts at tile 2.
	const std::array<std::uint8_t, 4> ink = rgba(textArt.windowColors[1]), shadow = rgba(textArt.windowColors[2]);
	const std::uint32_t shift = (window - 2) * 8;
	for (std::uint32_t y = 8; y < 40 && y < text.extent.height; ++y) {
		for (std::uint32_t x = 16; x + shift < 232 && x < text.extent.width; ++x) {
			const std::size_t i = (std::size_t{y} * text.extent.width + x) * 4;
			const std::array<std::uint8_t, 4> p{text.rgba[i], text.rgba[i + 1], text.rgba[i + 2], text.rgba[i + 3]};
			if (p == ink || p == shadow) {
				put(out, x + shift, y, color(p == ink ? 1 : 2));
			}
		}
	}
	return out;
}

render::Picture yesNoPicture(const MenuArt &art, const formats::Font &font, const std::vector<std::uint16_t> &yes,
							 const std::vector<std::uint16_t> &no, std::uint8_t cursor) {
	render::Picture out = menuWindow(art, 6, 4);
	write(out, font, art, yes, 8 + 8, 8 + 0);
	write(out, font, art, no, 8 + 8, 8 + 16);
	write(out, font, art, {kMenuCursor}, 8, 8 + 16 * std::int64_t{cursor > 0});
	return out;
}

}  // namespace pt::apps
