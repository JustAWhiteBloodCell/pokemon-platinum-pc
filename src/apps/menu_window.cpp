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
							 const std::vector<std::uint16_t> &no, std::uint8_t cursor, std::uint32_t columns,
							 std::int64_t wordsX) {
	render::Picture out = menuWindow(art, columns, 4);
	letters(out, font, art, yes, 8 + wordsX, 8 + 0);
	letters(out, font, art, no, 8 + wordsX, 8 + 16);
	letters(out, font, art, std::array{kMenuCursor}, 8, 8 + 16 * std::int64_t{cursor > 0});
	return out;
}

namespace {

// Where a script's menu puts its letters in the window (field-menus.md, Script menus): the cursor, then the options'
// texts; a list one row lower and its cursor further in.
struct MenuPlaces {
	std::int64_t cursorX, textX, top;
};
constexpr MenuPlaces kChoicePlaces{0, 11, 0}, kListPlaces{2, 12, 1};
constexpr std::uint32_t kMenuRowTiles = 2, kTile = 8;
// Each column of the window takes the widest option's width plus kColumnRoom pixels, rounded up to whole tiles; the
// columns' letters stand the widest width plus kColumnGap pixels apart, not on the tiles.
constexpr std::int64_t kColumnRoom = 12, kColumnGap = 22;

}  // namespace

render::Picture scriptMenuPicture(const MenuArt &art, const formats::Font &font,
								  const std::vector<std::vector<std::uint16_t>> &texts, ScriptMenuLook look) {
	const MenuPlaces places = look.list ? kListPlaces : kChoicePlaces;
	const std::size_t columns = std::max<std::size_t>(look.columns, 1);
	const std::size_t perColumn = look.list ? std::min(texts.size(), kListRows) : (texts.size() + columns - 1) / columns;
	std::int64_t widest = 0;
	for (const auto &t : texts) {
		widest = std::max(widest, lettersWidth(font, t));
	}
	const std::int64_t pitch = widest + kColumnGap;
	const auto across = look.wide != 0 ? look.wide
									   : static_cast<std::uint32_t>((widest + kColumnRoom + kTile - 1) / kTile) *
											 static_cast<std::uint32_t>(columns);
	const auto rows = static_cast<std::uint32_t>(std::max<std::size_t>(perColumn, 1)) * kMenuRowTiles;
	render::Picture out = menuWindow(art, across, rows);
	// The letters are drawn in the window alone: a column's that runs past its right edge is cut there.
	render::Picture inside{{across * kTile, rows * kTile}, std::vector<std::uint8_t>(std::size_t{across} * rows * kTile * kTile * 4, 0)};
	const std::size_t first = look.list ? look.top : 0;
	for (std::size_t i = first; i < texts.size() && i < first + perColumn * columns; ++i) {
		const std::size_t slot = i - first;
		const std::int64_t x = static_cast<std::int64_t>(slot / perColumn) * pitch;
		const std::int64_t y = places.top + static_cast<std::int64_t>(slot % perColumn * kMenuRowTiles * kTile);
		letters(inside, font, art, texts[i], x + places.textX, y);
		if (i == look.cursor) {
			letters(inside, font, art, std::array{kMenuCursor}, x + places.cursorX, y);
		}
	}
	pasteOpaque(out, inside, kTile, kTile);
	return out;
}

Result<render::Picture> tutorCostsPicture(const MenuArt &art, const formats::Font &font,
										  std::span<const formats::Message> bank,
										  const std::array<std::uint8_t, kTutorShards> &costs) {
	constexpr std::int64_t kLine = 16;
	// Leading zeros are left blank, with a space as wide as a digit; the line's buffer command takes the digits.
	constexpr std::uint16_t kDigitSpace = 0x1E2, kBufferGroup = 0x01;
	if (bank.size() <= kTutorCostEntry) {
		return std::unexpected(Error{"bank " + std::to_string(kYesNoBank) + " has no tutor's cost line"});
	}
	render::Picture out = menuWindow(art, kTutorCostsColumns, kTutorCostsRows);
	for (std::size_t i = 0; i < kTutorShards; ++i) {
		std::vector<std::uint16_t> digits = numberCodes(costs[i], kTutorCostDigits);
		for (std::size_t d = 0; d + 1 < digits.size() && digits[d] == kDigitZero; ++d) {
			digits[d] = kDigitSpace;
		}
		std::vector<std::uint16_t> line;
		for (const formats::Token &t : bank[kTutorCostEntry].tokens) {
			if (t.kind == formats::Token::Kind::Character) {
				line.push_back(t.code);
			} else if (t.kind == formats::Token::Kind::Command && t.code >> 8 == kBufferGroup) {
				line.insert(line.end(), digits.begin(), digits.end());
			}
		}
		const auto y = kTile + static_cast<std::int64_t>(2 * i) * kLine;
		letters(out, font, art, characters(bank[kTutorShardEntry + i]), kTile, y);
		letters(out, font, art, line, kTile, y + kLine);
	}
	return out;
}

std::size_t listTop(std::size_t top, std::size_t cursor, std::size_t count, std::size_t margin) {
	const std::size_t last = count > kListRows ? count - kListRows : 0;  // the top row with the list's end shown
	if (cursor < top + margin) {
		top = cursor > margin ? cursor - margin : 0;
	} else if (cursor + margin + 1 > top + kListRows) {
		top = cursor + margin + 1 - kListRows;
	}
	return std::min(top, last);
}

std::array<std::int32_t, 2> scriptMenuAt(std::uint8_t x, std::uint8_t y, bool fromRight, bool fromBottom,
										 render::Extent picture) {
	const auto windowWidth = static_cast<std::int32_t>(picture.width) - 2 * static_cast<std::int32_t>(kTile);
	const auto windowHeight = static_cast<std::int32_t>(picture.height) - 2 * static_cast<std::int32_t>(kTile);
	std::int32_t left = static_cast<std::int32_t>(kTile) * x, top = static_cast<std::int32_t>(kTile) * y;
	if (fromRight) {
		left -= windowWidth;
	}
	if (fromBottom) {
		top -= windowHeight;
	}
	return {left - static_cast<std::int32_t>(kTile), top - static_cast<std::int32_t>(kTile)};
}

}  // namespace pt::apps
