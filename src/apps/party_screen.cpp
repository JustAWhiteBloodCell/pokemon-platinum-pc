#include "apps/party_screen.h"

#include <algorithm>

#include "apps/battle_view.h"
#include "apps/menu_draw.h"
#include "apps/pointing.h"
#include "convert/g2d.h"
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

constexpr char kIcons[] = "poketool/icongra/pl_poke_icon.narc";
// The icons' colour rows, one byte an icon index from 0, in the ARM9 code (field-menus.md, Party screen).
constexpr rom::CodeTable kIconRowsTable{std::nullopt, 0xF0780};
constexpr std::uint32_t kIconRowsCount = 0x21C;
// Species whose icon depends on a form: Unown, Deoxys, Burmy, Wormadam, Shellos, Gastrodon, Rotom, Giratina, Shaymin.
constexpr std::array<std::uint16_t, 9> kFormSpecies{201, 386, 412, 413, 422, 423, 479, 487, 492};

// The sprites' centres, in pixels, by panel: the ball, the icon and the cursor's frame; CANCEL's box.
constexpr std::array<std::array<std::int32_t, 2>, 6> kBallAt{{{16, 14}, {144, 22}, {16, 62}, {144, 70}, {16, 110}, {144, 118}}};
constexpr std::array<std::array<std::int32_t, 2>, 6> kIconAt{{{30, 16}, {158, 24}, {30, 64}, {158, 72}, {30, 112}, {158, 120}}};
constexpr std::array<std::array<std::int32_t, 2>, 6> kCursorAt{{{64, 25}, {192, 33}, {64, 73}, {192, 81}, {64, 121}, {192, 129}}};
constexpr std::array<std::int32_t, 2> kCancelBoxAt{232, 176};

template <class T>
Result<T> iconMember(const fs::Tree &tree, std::size_t n, Result<T> (*read)(rom::Bytes)) {
	auto bytes = tree.member(kIcons, n);
	auto out = bytes ? read(*bytes) : std::unexpected(Error{bytes.error().message});
	if (!out) {
		return std::unexpected(Error{std::string(kIcons) + " member " + std::to_string(n) + ": " + out.error().message});
	}
	return out;
}

Result<SpriteArt> sprite(const fs::Tree &tree, std::size_t tiles, std::size_t cells, std::size_t needed) {
	auto t = member<formats::g2d::Tiles>(tree, tiles, formats::g2d::readTiles);
	auto c = member<formats::g2d::Cells>(tree, cells, formats::g2d::readCells);
	if (!t || !c) {
		return std::unexpected(!t ? t.error() : c.error());
	}
	if (c->cells.size() < needed) {
		return std::unexpected(Error{std::string(kArchive) + " member " + std::to_string(cells) + ": fewer than " +
									std::to_string(needed) + " cells"});
	}
	return SpriteArt{std::move(*t), std::move(*c)};
}

// Draws screen entry `e` at tile (tx, ty) of `out`, `shift` pixels to the right, in `colors`, colour 0 clear.
void drawEntry(render::Picture &out, const formats::g2d::Tiles &tiles, const std::vector<std::uint16_t> &colors,
			   const formats::g2d::ScreenEntry &e, std::uint8_t row, unsigned tx, unsigned ty,
			   std::int32_t shift = 0) {
	for (unsigned y = 0; y < 8; ++y) {
		for (unsigned x = 0; x < 8; ++x) {
			const std::uint8_t v = tiles.pixel(e.tile, e.flipX ? 7 - x : x, e.flipY ? 7 - y : y);
			const std::size_t c = std::size_t{row} * 16 + v;
			if (v == 0 || c >= colors.size()) {
				continue;
			}
			putPixel15(out, std::int64_t{tx * 8 + x} + shift, ty * 8 + y, colors[c]);
		}
	}
}

// A small tile, its 1 in ink and 2 in shadow.
void small(render::Picture &out, const formats::g2d::Tiles &digits, std::size_t tile, std::int64_t x, std::int64_t y,
		   std::uint16_t ink, std::uint16_t shadow) {
	for (unsigned ty = 0; ty < 8; ++ty) {
		for (unsigned tx = 0; tx < 8; ++tx) {
			const std::uint8_t v = digits.pixel(tile, tx, ty);
			if (v == 1 || v == 2) {
				putPixel15(out, x + tx, y + ty, v == 1 ? ink : shadow);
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

constexpr std::size_t kMarkedRow = 10;  // of member 16

// Member 16's colours with each member's panel row set (partyBackground).
std::vector<std::uint16_t> panelColors(const PartyArt &art, std::span<const PartyPanel, 6> panels) {
	std::vector<std::uint16_t> colors = art.colors.colors;
	for (std::size_t n = 0; n < panels.size(); ++n) {
		const PartyPanel &panel = panels[n];
		if (!panel.member) {
			continue;
		}
		// The bar's four colours: green from row 3, yellow from 4, red from 5 (field-menus.md, Party screen).
		// The panel's own colours by state: 3 plus 4 when chosen, plus 2 when fainted; 10 when marked.
		const std::size_t row = 3 + n, from = panel.hpClass == 1 ? 5 : panel.hpClass == 2 ? 4 : 3;
		const std::size_t base = panel.marked ? kMarkedRow : 3u + (panel.chosen ? 4u : 0u) + (panel.hpClass == 0 ? 2u : 0u);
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
	if (colors->colors.size() < 16 * (kMarkedRow + 1)) {
		return std::unexpected(Error{std::string(kArchive) + " member 16: fewer than 11 rows of colours"});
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
	auto ball = sprite(tree, 2, 1, 2);
	auto cursor = sprite(tree, 7, 6, 2);
	auto cancelBox = sprite(tree, 11, 10, 2);
	auto spriteColors = member<formats::g2d::Palettes>(tree, 8, formats::g2d::readPalettes);
	auto iconCells = iconMember<formats::g2d::Cells>(tree, 4, formats::g2d::readCells);
	auto iconColors = iconMember<formats::g2d::Palettes>(tree, 0, formats::g2d::readPalettes);
	if (!ball || !cursor || !cancelBox || !spriteColors || !iconCells || !iconColors) {
		return std::unexpected(!ball ? ball.error() : !cursor ? cursor.error() : !cancelBox ? cancelBox.error()
							   : !spriteColors ? spriteColors.error() : !iconCells ? iconCells.error() : iconColors.error());
	}
	constexpr std::size_t kMarkTiles = 20, kMarkCells = 19, kMarkColors = 21, kMarkKinds = 2;
	auto heldMark = sprite(tree, kMarkTiles, kMarkCells, kMarkKinds);
	auto markColors = member<formats::g2d::Palettes>(tree, kMarkColors, formats::g2d::readPalettes);
	if (!heldMark || !markColors) {
		return std::unexpected(!heldMark ? heldMark.error() : markColors.error());
	}
	if (markColors->colors.size() < 16) {
		return std::unexpected(Error{std::string(kArchive) + " member 21: fewer than 16 colours"});
	}
	if (iconCells->cells.size() < 2 || iconColors->colors.size() < 16 * 3 || spriteColors->colors.size() < 16) {
		return std::unexpected(Error{"the party screen's sprites: too few icon cells or colours"});
	}
	const auto rows = rom::codeAt(tree.image(), kIconRowsTable, kIconRowsCount);
	if (!rows) {
		return std::unexpected(Error{"the party screen's icon colour rows: " + rows.error().message});
	}
	return PartyArt{std::move(*tiles), std::move(*colors), std::move(*back), std::move(*pieces), std::move(*font),
					std::move(*digits), characters((*bank)[kCancelEntry]), characters((*bank)[kMaleEntry]),
					characters((*bank)[kFemaleEntry]), characters((*bank)[kPromptEntry]), std::move(*box),
					std::move(*ball), std::move(*cursor), std::move(*cancelBox), std::move(*spriteColors),
					std::move(*iconCells), std::move(*iconColors), std::vector<std::uint8_t>(rows->begin(), rows->end()),
					std::move(*heldMark), std::move(*markColors)};
}

Result<PartyIcon> readPartyIcon(const fs::Tree &tree, const PartyArt &art, std::uint16_t species) {
	if (species == 0 || species >= 494 || std::ranges::contains(kFormSpecies, species)) {
		return std::unexpected(Error{"the party screen: no icon read for species " + std::to_string(species) +
									" (eggs and forms are not read yet)"});
	}
	if (species >= art.iconRows.size() || art.iconRows[species] > 2) {
		return std::unexpected(Error{"the party screen: species " + std::to_string(species) + " has no icon colour row"});
	}
	auto tiles = iconMember<formats::g2d::Tiles>(tree, species + 7u, formats::g2d::readTiles);
	if (!tiles) {
		return std::unexpected(tiles.error());
	}
	return PartyIcon{std::move(*tiles), art.iconRows[species]};
}

render::Picture partyBackground(const PartyArt &art, std::span<const PartyPanel, 6> panels) {
	render::Picture out{render::kDsScreen, std::vector<std::uint8_t>(std::size_t{256} * 192 * 4, 0)};
	const auto backdrop = rgbaOf15(art.colors.colors[0]);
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
				constexpr unsigned kBarRow = 3, kBarFrom = 6;
				const unsigned from = panel.noBar && y == kBarRow && x >= kBarFrom ? y + 1 : y;
				const auto &e = art.pieces.at(x, (!panel.member ? 12u : n == 0 ? 0u : 6u) + from);
				drawEntry(out, art.tiles, colors, e, panel.member ? row : e.palette, px + x, py + y, panel.shift);
			}
		}
	}
	return out;
}

std::uint8_t partyIconFrame(const PartyMemberShown &member, std::uint32_t frames) {
	const std::uint32_t fill = barFill(member.hp, member.maxHp, 48);
	if (member.hp == 0 || fill == 0) {
		return 0;
	}
	const std::uint32_t period = member.hp >= member.maxHp ? 8 : fill > 24 ? 12 : fill * 5 >= 48 ? 24 : 40;
	// The first frame shows 2 frames short of a whole period.
	return static_cast<std::uint8_t>((frames + 2) / period & 1);
}

void drawPartyIcon(render::Picture &out, const PartyArt &art, const PartyIcon &icon, std::uint8_t frame, std::int32_t cx,
				   std::int32_t cy) {
	formats::g2d::Palettes row = art.iconColors;
	for (std::size_t r = 0; r * 16 < row.colors.size(); ++r) {
		std::copy_n(art.iconColors.colors.begin() + icon.row * 16, 16, row.colors.begin() + static_cast<std::ptrdiff_t>(r * 16));
	}
	drawCellAt(out, art.iconCells, frame & 1, icon.tiles, row, cx, cy);
}

void drawPanelLabel(render::Picture &out, const PartyArt &art, std::size_t panel, std::span<const std::uint16_t> label) {
	constexpr std::int64_t kColumn = 6, kRow = 4, kTile = 8;  // from the panel's place, in tiles
	constexpr std::size_t kInk = 15, kShadow = 14;            // the names' colours
	writeLetters(out, art.font, label, (kPartyPanels[panel][0] + kColumn) * kTile, (kPartyPanels[panel][1] + kRow) * kTile,
				 art.colors.colors[kInk], art.colors.colors[kShadow]);
}

void drawGenderSign(render::Picture &out, const PartyArt &art, bool female, std::int64_t x, std::int64_t y) {
	const std::vector<std::uint16_t> colors = panelColors(art, std::array<PartyPanel, 6>{});
	const auto c = [&](std::size_t k) { return colors[k]; };
	writeLetters(out, art.font, female ? art.female : art.male, x, y, c(female ? 5 : 3), c(female ? 6 : 4));
}

render::Picture partyPicture(const PartyArt &art, std::span<const std::optional<PartyMemberShown>> members,
							 std::uint8_t cursor, std::span<const PartyIcon *const> icons,
							 std::array<std::uint8_t, 6> frames, const std::vector<std::uint16_t> *prompt, bool picked,
							 bool noPrompt, bool confirmRow, const std::optional<PartyChange> &change) {
	std::array<PartyPanel, 6> panels{};
	for (std::size_t n = 0; n < std::min<std::size_t>(members.size(), 6); ++n) {
		if (const auto &m = members[n]) {
			const std::uint32_t fill = barFill(m->hp, m->maxHp, 48);
			const auto hpClass = static_cast<std::uint8_t>(fill == 0 ? 0 : fill > 24 ? 4 : fill * 5 >= 48 ? 2 : 1);
			const bool marked = change && change->marked && (n == change->from || n == change->to.value_or(cursor));
			const std::int32_t side = kPartyPanels[n][0] == 0 ? -1 : 1;
			panels[n] = {true, n == cursor, hpClass, m->able.has_value(), marked, marked && change->to ? side * change->out : 0};
		}
	}
	render::Picture out = partyBackground(art, panels);
	const std::vector<std::uint16_t> colors = panelColors(art, panels);
	const auto c = [&](std::size_t row, std::size_t k) { return colors[row * 16 + k]; };
	const std::size_t count = std::min<std::size_t>(members.size(), 6);
	std::size_t shown = 0;
	for (std::size_t n = 0; n < count; ++n) {
		shown = members[n] ? n + 1 : shown;
	}
	// CANCEL's box, lit while the cursor is past the members.
	const std::size_t cancelStop = shown + (confirmRow ? 1 : 0);
	drawCellAt(out, art.cancelBox.cells, cursor >= cancelStop ? 1 : 0, art.cancelBox.tiles, art.spriteColors, kCancelBoxAt[0],
			 kCancelBoxAt[1]);
	// CANCEL, centred in its window of 5 x 2 tiles at tile (26, 21).
	std::int64_t width = 0;
	for (const std::uint16_t code : art.cancel) {
		width += code >= 1 && code <= art.font.widths.size() ? art.font.widths[code - 1u] : 0;
	}
	writeLetters(out, art.font, art.cancel, 26 * 8 + (40 - width) / 2, 21 * 8, c(0, 15), c(0, 14));
	for (std::size_t n = 0; n < std::min<std::size_t>(members.size(), 6); ++n) {
		const auto &m = members[n];
		if (!m) {
			continue;
		}
		const std::int64_t x = kPartyPanels[n][0] * 8 + panels[n].shift, y = kPartyPanels[n][1] * 8;
		writeLetters(out, art.font, m->name, x + 48, y + 8, c(0, 15), c(0, 14));
		if (m->female) {
			drawGenderSign(out, art, *m->female, x + 48 + 64, y + 8);
		}
		// The level sign, two small tiles, then the level.
		small(out, art.digits, 11, x + 5, y + 34, c(0, 15), c(0, 14));
		small(out, art.digits, 12, x + 13, y + 34, c(0, 15), c(0, 14));
		number(out, art.digits, m->level, x + 21, y + 34, false, c(0, 15), c(0, 14));
		if (m->able) {
			continue;  // a label takes the HP's place (drawContestLabels, drawPanelLabel)
		}
		number(out, art.digits, m->hp, x + 56 + 4, y + 34, true, c(0, 15), c(0, 14));
		small(out, art.digits, 10, x + 56 + 28, y + 34, c(0, 15), c(0, 14));
		number(out, art.digits, m->maxHp, x + 56 + 36, y + 34, false, c(0, 15), c(0, 14));
		const std::uint32_t fill = barFill(m->hp, m->maxHp, 48);
		for (std::uint32_t bx = 0; bx < fill; ++bx) {
			for (std::int64_t by = 2; by <= 5; ++by) {
				putPixel15(out, x + 64 + bx, y + 24 + by, c(3 + n, by == 2 || by == 5 ? 10 : 9));
			}
		}
	}
	// Sprites over BG 1, the earlier drawn under the later: the cursor's frame, then the balls and the icons from the
	// last panel up.
	const auto frameRound = [&](std::uint8_t at, bool grey, std::size_t firstCell) {
		constexpr std::size_t kRow = 16;
		formats::g2d::Palettes frameColors = art.spriteColors;
		if (grey && frameColors.colors.size() >= 2 * kRow) {
			frameColors.colors.erase(frameColors.colors.begin(), frameColors.colors.begin() + kRow);
		}
		drawCellAt(out, art.cursor.cells, firstCell + (at == 0 ? 1 : 0), art.cursor.tiles, frameColors, kCursorAt[at][0], kCursorAt[at][1]);
	};
	constexpr std::size_t kCursorCells = 0, kMarkedCells = 2;  // the first panel's is the second of each
	if (cursor < shown && (!change || change->framed)) {
		frameRound(cursor, picked, kCursorCells);
	}
	if (change && change->framed && change->from < shown) {
		frameRound(change->from, false, kMarkedCells);
	}
	for (std::size_t n = count; n-- > 0;) {
		if (members[n]) {
			drawCellAt(out, art.ball.cells, n == cursor ? 1 : 0, art.ball.tiles, art.spriteColors, kBallAt[n][0] + panels[n].shift, kBallAt[n][1]);
		}
	}
	for (std::size_t n = std::min(count, icons.size()); n-- > 0;) {
		if (!members[n] || !icons[n]) {
			continue;
		}
		const std::uint8_t frame = frames[n] & 1;
		std::int32_t x = kIconAt[n][0] + panels[n].shift, y = kIconAt[n][1];
		if (n == cursor) {
			// The chosen icon sits 2 down and right, and hops while its animation moves (field-menus.md).
			x += 2;
			y += 2;
			if (members[n]->hp > 0) {
				y += frame == 0 ? -3 : 1;
			}
		}
		drawPartyIcon(out, art, *icons[n], frame, x, y);
	}
	// The mark's cell lies 8 left of its anchor, 8 right and down of the icon's centre.
	constexpr std::int32_t kMarkFromIcon = 8;
	for (std::size_t n = 0; n < count; ++n) {
		if (members[n] && members[n]->held != HeldMark::None) {
			const std::size_t cell = members[n]->held == HeldMark::Mail ? 1 : 0;
			drawCellAt(out, art.heldMark.cells, cell, art.heldMark.tiles, art.markColors, kIconAt[n][0] + panels[n].shift + kMarkFromIcon,
					 kIconAt[n][1] + kMarkFromIcon);
		}
	}
	if (noPrompt) {
		return out;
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
						putPixel15(out, column * 8 + x, (20 + row) * 8 + y, tile ? art.box.frameColors[v] : art.box.windowColors[15]);
					}
				}
			}
		}
	}
	writeLetters(out, art.font, prompt != nullptr ? *prompt : art.prompt, 16, 168, art.box.windowColors[1], art.box.windowColors[2]);
	return out;
}

input::Actions pointedParty(std::uint8_t &cursor, std::size_t members, input::Actions pressed,
							 const input::Pointer &pointer, bool confirmRow) {
	// The panels are 16 x 6 tiles at kPartyPanels; CANCEL's box is centred on kCancelBoxAt, 48 x 24.
	constexpr int kTile = 8, kPanelWidth = 16 * kTile, kPanelHeight = 6 * kTile, kBoxWidth = 48, kBoxHeight = 24;
	const std::size_t shown = std::min<std::size_t>(members, kPartyPanels.size());
	std::optional<std::size_t> under;
	for (std::size_t k = 0; k < shown; ++k) {
		const pointing::Spot panel{kPartyPanels[k][0] * kTile, kPartyPanels[k][1] * kTile, kPanelWidth, kPanelHeight};
		if (const auto p = pointing::pixel(pointer); p && panel.has(*p)) {
			under = k;
		}
	}
	const pointing::Spot cancel{kCancelBoxAt[0] - kBoxWidth / 2, kCancelBoxAt[1] - kBoxHeight / 2, kBoxWidth, kBoxHeight};
	if (!under && pointing::clickedIn(cancel, pointer)) {
		under = shown + (confirmRow ? 1 : 0);
	}
	const pointing::Spot confirm{kConfirmBoxAt[0] - kBoxWidth / 2, kConfirmBoxAt[1] - kBoxHeight / 2, kBoxWidth, kBoxHeight};
	if (!under && confirmRow && pointing::clickedIn(confirm, pointer)) {
		under = shown;
	}
	if (under && (pointer.moved || pointer.clicked)) {
		cursor = static_cast<std::uint8_t>(*under);
	}
	return under && pointer.clicked ? pointing::with(pressed, input::Action::Confirm) : pressed;
}

}  // namespace pt::apps
