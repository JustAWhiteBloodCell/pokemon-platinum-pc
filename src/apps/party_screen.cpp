#include "apps/party_screen.h"

#include <algorithm>

#include "apps/battle_view.h"
#include <string>

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

constexpr char kArchive[] = "graphic/pl_plist_gra.narc";

template <class T>
Result<T> member(const fs::Tree &tree, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(kArchive, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(Error{std::string(kArchive) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

std::array<std::uint8_t, 4> rgba(std::uint16_t c) {
	const auto five = [&](int shift) { return static_cast<std::uint8_t>((c >> shift & 31) << 3 | (c >> shift & 31) >> 2); };
	return {five(0), five(5), five(10), 255};
}

// Draws screen entry `e` at tile (tx, ty) of `out` in `colors`, colour 0 clear.
void drawEntry(render::Picture &out, const formats::g2d::Tiles &tiles, const std::vector<std::uint16_t> &colors,
			   const formats::g2d::ScreenEntry &e, std::uint8_t row, unsigned tx, unsigned ty) {
	for (unsigned y = 0; y < 8; ++y) {
		for (unsigned x = 0; x < 8; ++x) {
			const std::uint8_t v = tiles.pixel(e.tile, e.flipX ? 7 - x : x, e.flipY ? 7 - y : y);
			const std::size_t c = std::size_t{row} * 16 + v;
			if (v == 0 || c >= colors.size()) {
				continue;
			}
			const auto px = rgba(colors[c]);
			std::ranges::copy(px, out.rgba.begin() + static_cast<std::ptrdiff_t>(((ty * 8 + y) * out.extent.width + tx * 8 + x) * 4));
		}
	}
}

std::vector<std::uint16_t> charactersOf(const formats::Message &message) {
	std::vector<std::uint16_t> out;
	for (const formats::Token &t : message.tokens) {
		if (t.kind == formats::Token::Kind::Character) {
			out.push_back(t.code);
		}
	}
	return out;
}

void put(render::Picture &out, std::int64_t x, std::int64_t y, std::uint16_t color) {
	if (x >= 0 && y >= 0 && x < out.extent.width && y < out.extent.height) {
		std::ranges::copy(rgba(color), out.rgba.begin() + static_cast<std::ptrdiff_t>((static_cast<std::size_t>(y) * out.extent.width +
																					 static_cast<std::size_t>(x)) * 4));
	}
}

// The font's letters from (x, y), its ink and shadow in `ink` and `shadow`.
void write(render::Picture &out, const formats::Font &font, std::span<const std::uint16_t> codes, std::int64_t x,
		   std::int64_t y, std::uint16_t ink, std::uint16_t shadow) {
	for (const std::uint16_t code : codes) {
		if (code < 1 || code > font.glyphs.size()) {
			continue;
		}
		const std::size_t g = code - 1u;
		for (int gy = 0; gy < formats::Font::cell; ++gy) {
			for (int gx = 0; gx < formats::Font::cell; ++gx) {
				const std::uint8_t v = font.glyphs[g][static_cast<std::size_t>(gy * formats::Font::cell + gx)];
				if (v == 1 || v == 2) {
					put(out, x + gx, y + gy, v == 1 ? ink : shadow);
				}
			}
		}
		x += g < font.widths.size() ? font.widths[g] : formats::Font::cell;
	}
}

// A small tile, its 1 in ink and 2 in shadow.
void small(render::Picture &out, const formats::g2d::Tiles &digits, std::size_t tile, std::int64_t x, std::int64_t y,
		   std::uint16_t ink, std::uint16_t shadow) {
	for (unsigned ty = 0; ty < 8; ++ty) {
		for (unsigned tx = 0; tx < 8; ++tx) {
			const std::uint8_t v = digits.pixel(tile, tx, ty);
			if (v == 1 || v == 2) {
				put(out, x + tx, y + ty, v == 1 ? ink : shadow);
			}
		}
	}
}

// A number in three slots of 8 pixels from x, left- or right-aligned.
void number(render::Picture &out, const formats::g2d::Tiles &digits, std::uint32_t value, std::int64_t x, std::int64_t y,
			bool right, std::uint16_t ink, std::uint16_t shadow) {
	std::vector<std::uint8_t> shown;
	do {
		shown.insert(shown.begin(), static_cast<std::uint8_t>(value % 10));
		value /= 10;
	} while (value != 0 && shown.size() < 3);
	const std::size_t first = right ? 3 - shown.size() : 0;
	for (std::size_t k = 0; k < shown.size(); ++k) {
		small(out, digits, shown[k], x + 8 * static_cast<std::int64_t>(first + k), y, ink, shadow);
	}
}

// Member 16's colours with each member's panel row set (partyBackground).
std::vector<std::uint16_t> panelColors(const PartyArt &art, std::span<const PartyPanel, 6> panels) {
	std::vector<std::uint16_t> colors = art.colors.colors;
	for (std::size_t n = 0; n < panels.size(); ++n) {
		const PartyPanel &panel = panels[n];
		if (!panel.member) {
			continue;
		}
		// The bar's four colours: green from row 3, yellow from 4, red from 5 (field-menus.md, Party screen).
		// The panel's own colours by state: 3 plus 4 when chosen, plus 2 when fainted.
		const std::size_t row = 3 + n, from = panel.hpClass == 1 ? 5 : panel.hpClass == 2 ? 4 : 3;
		const std::size_t base = 3u + (panel.chosen ? 4u : 0u) + (panel.hpClass == 0 ? 2u : 0u);
		for (std::size_t k = 0; k < 16; ++k) {
			colors[row * 16 + k] = art.colors.colors[(k >= 9 && k <= 12 ? from : base) * 16 + k];
		}
	}
	return colors;
}

}  // namespace

Result<PartyArt> readPartyArt(const fs::Tree &tree) {
	auto tiles = member<formats::g2d::Tiles>(tree, 15, formats::g2d::readTiles);
	auto colors = member<formats::g2d::Palettes>(tree, 16, formats::g2d::readPalettes);
	auto back = member<formats::g2d::Screen>(tree, 17, formats::g2d::readScreen);
	auto pieces = member<formats::g2d::Screen>(tree, 22, formats::g2d::readScreen);
	if (!tiles || !colors || !back || !pieces) {
		return std::unexpected(!tiles ? tiles.error() : !colors ? colors.error() : !back ? back.error() : pieces.error());
	}
	for (const formats::g2d::Screen *s : {&*back, &*pieces}) {
		if (s->width < 256 || s->height < 256 || s->kind != 0) {
			return std::unexpected(Error{std::string(kArchive) + ": a screen smaller than 256 x 256 or not of text kind"});
		}
	}
	if (colors->colors.size() < 16 * 10) {
		return std::unexpected(Error{std::string(kArchive) + " member 16: fewer than 10 rows of colours"});
	}
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto fontFile = fonts ? fonts->member(0) : std::unexpected(fonts.error());
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	auto digitsFile = tree.member("graphic/pl_font.narc", 4);
	auto digits = digitsFile ? formats::g2d::readTiles(*digitsFile) : std::unexpected(Error{digitsFile.error().message});
	auto banks = tree.archive("msgdata/pl_msg.narc");
	auto bankFile = banks ? banks->member(kPartyBank) : std::unexpected(banks.error());
	auto bank = bankFile && font ? formats::readBank(*bankFile, font->glyphs.size()) : std::unexpected(Error{"no font"});
	if (!font || !digits || !bank) {
		return std::unexpected(Error{"the party screen's words: " + (!font ? font.error().message : !digits ? digits.error().message : bank.error().message)});
	}
	auto box = readMessageArt(tree);
	if (!box) {
		return std::unexpected(box.error());
	}
	if (bank->size() <= kPromptEntry || digits->count() < 13) {
		return std::unexpected(Error{"the party screen's words: bank 453 or the small digits are short"});
	}
	return PartyArt{std::move(*tiles), std::move(*colors), std::move(*back), std::move(*pieces), std::move(*font),
					std::move(*digits), charactersOf((*bank)[kCancelEntry]), charactersOf((*bank)[kMaleEntry]),
					charactersOf((*bank)[kFemaleEntry]), charactersOf((*bank)[kPromptEntry]), std::move(*box)};
}

render::Picture partyBackground(const PartyArt &art, std::span<const PartyPanel, 6> panels) {
	render::Picture out{render::kDsScreen, std::vector<std::uint8_t>(std::size_t{256} * 192 * 4, 0)};
	const auto backdrop = rgba(art.colors.colors[0]);
	for (std::size_t i = 0; i < out.rgba.size(); i += 4) {
		std::ranges::copy(backdrop, out.rgba.begin() + static_cast<std::ptrdiff_t>(i));
	}
	const std::vector<std::uint16_t> colors = panelColors(art, panels);
	for (unsigned ty = 0; ty < 24; ++ty) {
		for (unsigned tx = 0; tx < 32; ++tx) {
			const auto &e = art.back.at(tx, ty);
			drawEntry(out, art.tiles, colors, e, e.palette, tx, ty);
		}
	}
	for (std::size_t n = 0; n < panels.size(); ++n) {
		const PartyPanel &panel = panels[n];
		const auto row = static_cast<std::uint8_t>(3 + n);
		const auto [px, py] = kPartyPanels[n];
		for (unsigned y = 0; y < 6; ++y) {
			for (unsigned x = 0; x < 16; ++x) {
				// The first panel's piece is the sheet's top one, the others' the one below it.
				const auto &e = art.pieces.at(x, (!panel.member ? 12u : n == 0 ? 0u : 6u) + y);
				drawEntry(out, art.tiles, colors, e, panel.member ? row : e.palette, px + x, py + y);
			}
		}
	}
	return out;
}

render::Picture partyPicture(const PartyArt &art, std::span<const std::optional<PartyMemberShown>> members,
							 std::uint8_t cursor) {
	std::array<PartyPanel, 6> panels{};
	for (std::size_t n = 0; n < std::min<std::size_t>(members.size(), 6); ++n) {
		if (const auto &m = members[n]) {
			const std::uint32_t fill = barFill(m->hp, m->maxHp, 48);
			panels[n] = {true, n == cursor, static_cast<std::uint8_t>(fill == 0 ? 0 : fill > 24 ? 4 : fill * 5 >= 48 ? 2 : 1)};
		}
	}
	render::Picture out = partyBackground(art, panels);
	const std::vector<std::uint16_t> colors = panelColors(art, panels);
	const auto c = [&](std::size_t row, std::size_t k) { return colors[row * 16 + k]; };
	// CANCEL, centred in its window of 5 x 2 tiles at tile (26, 21).
	std::int64_t width = 0;
	for (const std::uint16_t code : art.cancel) {
		width += code >= 1 && code <= art.font.widths.size() ? art.font.widths[code - 1u] : 0;
	}
	write(out, art.font, art.cancel, 26 * 8 + (40 - width) / 2, 21 * 8, c(0, 15), c(0, 14));
	for (std::size_t n = 0; n < std::min<std::size_t>(members.size(), 6); ++n) {
		const auto &m = members[n];
		if (!m) {
			continue;
		}
		const std::int64_t x = kPartyPanels[n][0] * 8, y = kPartyPanels[n][1] * 8;
		write(out, art.font, m->name, x + 48, y + 8, c(0, 15), c(0, 14));
		if (m->female) {
			write(out, art.font, *m->female ? art.female : art.male, x + 48 + 64, y + 8, c(0, *m->female ? 5 : 3),
				  c(0, *m->female ? 6 : 4));
		}
		// The level sign, two small tiles, then the level.
		small(out, art.digits, 11, x + 5, y + 34, c(0, 15), c(0, 14));
		small(out, art.digits, 12, x + 13, y + 34, c(0, 15), c(0, 14));
		number(out, art.digits, m->level, x + 21, y + 34, false, c(0, 15), c(0, 14));
		number(out, art.digits, m->hp, x + 56 + 4, y + 34, true, c(0, 15), c(0, 14));
		small(out, art.digits, 10, x + 56 + 28, y + 34, c(0, 15), c(0, 14));
		number(out, art.digits, m->maxHp, x + 56 + 36, y + 34, false, c(0, 15), c(0, 14));
		const std::uint32_t fill = barFill(m->hp, m->maxHp, 48);
		for (std::uint32_t bx = 0; bx < fill; ++bx) {
			for (std::int64_t by = 2; by <= 5; ++by) {
				put(out, x + 64 + bx, y + 24 + by, c(3 + n, by == 2 || by == 5 ? 10 : 9));
			}
		}
	}
	// The box: the message box's frame tiles in its scheme (play.md, Talking), 2 on the left and 3 on the right of the
	// window, its rows the top, middle and bottom bands.
	for (std::uint32_t row = 0; row < 4; ++row) {
		for (std::uint32_t column = 0; column < 25; ++column) {
			const std::size_t band = row == 0 ? 0 : row == 3 ? 12 : 6;
			const std::optional<std::size_t> tile = column < 2 ? std::optional<std::size_t>(band + column)
												  : column >= 22 ? std::optional<std::size_t>(band + 3 + (column - 22))
												  : band != 6 ? std::optional<std::size_t>(band + 2)
															  : std::nullopt;
			for (unsigned y = 0; y < 8; ++y) {
				for (unsigned x = 0; x < 8; ++x) {
					const std::uint8_t v = tile ? art.box.frame.pixel(*tile, x, y) : 15;
					if (v != 0) {
						put(out, column * 8 + x, (20 + row) * 8 + y, tile ? art.box.frameColors[v] : art.box.windowColors[15]);
					}
				}
			}
		}
	}
	write(out, art.font, art.prompt, 16, 168, art.box.windowColors[1], art.box.windowColors[2]);
	return out;
}

}  // namespace pt::apps
