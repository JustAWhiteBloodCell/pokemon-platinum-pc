#include "apps/box_view.h"

#include "apps/menu_draw.h"
#include "apps/pointing.h"

namespace pt::apps {
namespace {

using sim::boxes::kBoxSlots;

// The whole screen is one window of 30 x 22 tiles in its frame.
constexpr std::uint32_t kWindowColumns = 30, kWindowRows = 22;
constexpr std::int64_t kTitleX = 16, kTitleY = 8;
// The party: two columns of three names, the cursor's arrow before the name.
constexpr std::int64_t kPartyX = 24, kPartyY = 32, kPartyColumnW = 112, kPartyRowH = 24;
constexpr unsigned kPartyColumns = 2;
// The box: six columns of five cells, a filled square for a Pokémon and an outline in the shadow's colour for an
// empty slot, the cursor's cell framed; the name under it.
constexpr std::int64_t kGridX = 40, kGridY = 28, kCell = 26, kMark = 16, kNameY = 164;
constexpr unsigned kGridColumns = 6;
// The menu's and the chooser's windows at the bottom right, below the party; the message's left of them.
constexpr std::int64_t kMenuX = 176, kMenuY = 104, kRowH = 16, kWordsX = 16;
constexpr std::uint32_t kMenuColumns = 8, kMessageColumns = 20, kMessageRows = 4;
constexpr std::int64_t kMessageX = 0, kMessageY = 128, kLineH = 16;
// Move mode: its buttons as framed boxes under the grid or the party (their words are pictures, not text), the
// cursor's framed again; what is held is a filled square at the top right.
constexpr std::int64_t kButtonY = 160, kButtonW = 64, kButtonH = 16, kPartyButtonX = 48, kCloseButtonX = 144,
					   kExitButtonX = 96, kHeldX = 216, kHeldY = 8, kMoveNameX = 96;
// Compare's panel, while it is shown: a window over the grid, the row labels left, then each side's column;
// the moves page lists each side's four moves under its name.
constexpr std::int64_t kPanelY = 24, kPanelRowsY = 24, kPanelLeftX = 80, kPanelSideW = 72, kMovesSideW = 112;
constexpr std::uint32_t kPanelRows = 20;
// The window's colours: 1 the ink, 2 its shadow, 15 the window.
constexpr std::size_t kInk = 1, kShadow = 2;

struct Pen {
	render::Picture &out;
	const BoxLook &look;
	void write(std::span<const std::uint16_t> codes, std::int64_t x, std::int64_t y) const {
		writeLetters(out, *look.font, codes, x, y, look.art->windowColors[kInk], look.art->windowColors[kShadow]);
	}
	void label(std::size_t n, std::int64_t x, std::int64_t y) const {
		if (n < look.labels->size()) {
			write(characters((*look.labels)[n]), x, y);
		}
	}
	void name(const Shown &s, std::int64_t x, std::int64_t y) const {
		if (s.species < look.species->size()) {
			write(characters((*look.species)[s.species]), x, y);
		}
	}
	void cursor(std::int64_t x, std::int64_t y) const { write(std::vector<std::uint16_t>{kMenuCursor}, x, y); }
	void box(std::int64_t x, std::int64_t y, std::int64_t side, bool filled, std::size_t color = kInk) const {
		for (std::int64_t dy = 0; dy < side; ++dy) {
			for (std::int64_t dx = 0; dx < side; ++dx) {
				const bool edge = dx == 0 || dy == 0 || dx == side - 1 || dy == side - 1;
				if (filled || edge) {
					putPixel15(out, x + dx, y + dy, look.art->windowColors[color]);
				}
			}
		}
	}
};

void drawParty(const Pen &pen, const BoxScreen &s) {
	for (std::size_t i = 0; i < s.shown().party.size(); ++i) {
		const std::int64_t x = kPartyX + kPartyColumnW * static_cast<std::int64_t>(i % kPartyColumns);
		const std::int64_t y = kPartyY + kPartyRowH * static_cast<std::int64_t>(i / kPartyColumns);
		pen.name(s.shown().party[i], x, y);
	}
	if (s.button()) {
		return;
	}
	const std::int64_t at = s.cursor();
	const std::int64_t col = at % kPartyColumns, row = at / kPartyColumns;
	pen.cursor(kPartyX - kWordsX / 2 + kPartyColumnW * col, kPartyY + kPartyRowH * row);
}

void drawBox(const Pen &pen, const BoxScreen &s) {
	const std::size_t first = std::size_t{s.shown().box} * kBoxSlots;
	pen.label(kBoxNameLabel + s.shown().box, kTitleX, kTitleY);
	for (std::size_t i = 0; i < kBoxSlots; ++i) {
		const std::int64_t x = kGridX + kCell * static_cast<std::int64_t>(i % kGridColumns);
		const std::int64_t y = kGridY + kCell * static_cast<std::int64_t>(i / kGridColumns);
		const std::int64_t in = (kCell - kMark) / 2;
		const bool filled = s.shown().slots[first + i].has_value();
		pen.box(x + in, y + in, kMark, filled, filled ? kInk : kShadow);
		if (i == s.cursor()) {
			pen.box(x, y, kCell, false);
		}
	}
	if (s.cursor() < kBoxSlots) {
		if (const auto &under = s.shown().slots[first + s.cursor()]) {
			// In move mode the buttons take the name's place under the grid; it goes right of the title.
			const bool move = s.mode() >= BoxMode::Move;
			pen.name(*under, move ? kMoveNameX : kTitleX, move ? kTitleY : kNameY);
		}
	}
}

void drawButtons(const Pen &pen, const BoxScreen &s) {
	const auto frame = [&](std::int64_t x, BoxButton b) {
		for (std::int64_t dx = 0; dx < kButtonW; ++dx) {
			for (const std::int64_t y : {kButtonY, kButtonY + kButtonH - 1}) {
				putPixel15(pen.out, x + dx, y, pen.look.art->windowColors[kInk]);
			}
		}
		if (s.button() == b) {
			pen.cursor(x - kWordsX / 2, kButtonY);
		}
	};
	if (s.inParty()) {
		frame(kExitButtonX, BoxButton::Exit);
	} else {
		frame(kPartyButtonX, BoxButton::Party);
		frame(kCloseButtonX, BoxButton::Close);
	}
	if (s.held() || s.shown().hand != 0) {
		pen.box(kHeldX, kHeldY, kMark, true);
	}
}

void writeMessageLine(const Pen &pen, std::uint8_t message, std::int64_t x, std::int64_t y) {
	if (message >= pen.look.messages->size()) {
		return;
	}
	std::vector<std::uint16_t> line;
	for (const formats::Token &t : (*pen.look.messages)[message].tokens) {
		if (t.kind == formats::Token::Kind::Layout) {
			break;
		}
		if (t.kind == formats::Token::Kind::Character) {
			line.push_back(t.code);
		}
	}
	pen.write(line, x, y);
}

void drawCompare(render::Picture &out, const Pen &pen, const BoxScreen &s) {
	render::Picture window = menuWindow(*pen.look.art, kWindowColumns - 2, kPanelRows);
	const Pen in{window, pen.look};
	const bool stats = s.page() == ComparePage::Stats;  // else the moves
	const std::int64_t sideW = stats ? kPanelSideW : kMovesSideW, firstX = stats ? kPanelLeftX : kTileSize;
	if (stats) {
		for (std::size_t r = 0; r < kCompareRows; ++r) {
			in.label(kCompareRowsLabel + r, kTileSize, kPanelRowsY + kRowH * static_cast<std::int64_t>(r));
		}
	} else {
		in.label(kCompareMovesLabel, kTileSize, kTileSize);
	}
	for (std::size_t side = 0; side < s.compared().size(); ++side) {
		const auto &shown = s.compared()[side];
		const std::int64_t x = firstX + sideW * static_cast<std::int64_t>(side);
		if (!shown) {
			continue;
		}
		in.name(*shown, x, stats ? kTileSize : kPanelRowsY - kTileSize);
		if (shown->egg) {
			writeMessageLine(in, kCompareEggMessage, x, kPanelRowsY);
			continue;
		}
		const Compared &c = shown->compared;
		const auto row = [&](std::size_t r) { return kPanelRowsY + kRowH * static_cast<std::int64_t>(r); };
		if (!stats) {
			for (std::size_t m = 0; m < c.moves.size(); ++m) {
				if (pen.look.moves && c.moves[m] != 0 && c.moves[m] < pen.look.moves->size()) {
					in.write(characters((*pen.look.moves)[c.moves[m]]), x, row(m + 1));
				}
			}
			continue;
		}
		if (pen.look.natures && c.nature < pen.look.natures->size()) {
			in.write(characters((*pen.look.natures)[c.nature]), x, row(0));
		}
		in.write(numberCodes(c.level), x, row(1));
		for (std::size_t k = 0; k < c.stats.size(); ++k) {
			in.write(numberCodes(c.stats[k]), x, row(2 + k));
		}
	}
	pasteOpaque(out, window, kTileSize, kPanelY);
}

void drawMenu(render::Picture &out, const Pen &pen, const BoxScreen &s) {
	render::Picture window = menuWindow(*pen.look.art, kMenuColumns, static_cast<std::uint32_t>(2 * s.menu().size()));
	const Pen in{window, pen.look};
	for (std::size_t i = 0; i < s.menu().size(); ++i) {
		static constexpr std::size_t kLabels[] = {kStoreLabel, kWithdrawLabel, kReleaseLabel, kCancelLabel,
												  kMoveLabel,  kPlaceLabel,	   kShiftLabel,	  kGiveLabel,
												  kTakeLabel,  kSwitchLabel,   kBagLabel,	  kSetLeftLabel,
												  kSetRightLabel, kJumpLabel, kTitleCancelLabel};
		const auto y = kTileSize + kRowH * static_cast<std::int64_t>(i);
		in.label(kLabels[static_cast<std::size_t>(s.menu()[i])], kTileSize + kWordsX, y);
	}
	in.cursor(kTileSize, kTileSize + kRowH * s.menuCursor());
	pasteOpaque(out, window, kMenuX, kMenuY);
}

void drawChooser(render::Picture &out, const Pen &pen, std::uint8_t box) {
	render::Picture window = menuWindow(*pen.look.art, kMenuColumns, 2);
	Pen{window, pen.look}.label(kBoxNameLabel + box, kTileSize + kWordsX, kTileSize);
	pasteOpaque(out, window, kMenuX, kMenuY);
}

void drawMessage(render::Picture &out, const Pen &pen, const BoxScreen &s) {
	render::Picture window = menuWindow(*pen.look.art, kMessageColumns, kMessageRows);
	if (*s.message() < pen.look.messages->size()) {
		// The message's lines; its buffers (a name) are left out.
		std::int64_t y = kTileSize;
		std::vector<std::uint16_t> line;
		const Pen in{window, pen.look};
		for (const formats::Token &t : (*pen.look.messages)[*s.message()].tokens) {
			if (t.kind == formats::Token::Kind::Layout) {
				in.write(line, kTileSize, y);
				line.clear();
				y += kLineH;
			} else if (t.kind == formats::Token::Kind::Character) {
				line.push_back(t.code);
			}
		}
		in.write(line, kTileSize, y);
	}
	pasteOpaque(out, window, kMessageX, kMessageY);
	if (s.answerCursor()) {
		const auto &l = *pen.look.labels;
		const auto yes = kYesLabel < l.size() ? characters(l[kYesLabel]) : std::vector<std::uint16_t>{};
		const auto no = kNoLabel < l.size() ? characters(l[kNoLabel]) : std::vector<std::uint16_t>{};
		const render::Picture menu = yesNoPicture(*pen.look.art, *pen.look.font, yes, no, *s.answerCursor());
		pasteOpaque(out, menu, kYesNoAt[0], kYesNoAt[1]);
	}
}

}  // namespace

render::Picture boxPicture(const BoxLook &look, const BoxScreen &s) {
	render::Picture out = menuWindow(*look.art, kWindowColumns, kWindowRows);
	if (look.art->windowColors.size() <= kShadow || !look.font || !look.species || !look.labels || !look.messages) {
		return out;
	}
	const Pen pen{out, look};
	if (s.inParty()) {
		drawParty(pen, s);
	} else {
		drawBox(pen, s);
	}
	if (s.mode() >= BoxMode::Move) {
		drawButtons(pen, s);
	}
	if (s.page()) {
		drawCompare(out, pen, s);
	}
	if (!s.menu().empty()) {
		drawMenu(out, pen, s);
	} else if (s.choosing()) {
		drawChooser(out, pen, *s.choosing());
	}
	if (s.message()) {
		drawMessage(out, pen, s);
	}
	return out;
}

std::optional<BoxSpot> boxSpotAt(const BoxScreen &s, const input::Pointer &pointer) {
	using Kind = BoxSpot::Kind;
	using pointing::Spot;
	const auto p = pointing::pixel(pointer);
	if (!p) {
		return std::nullopt;
	}
	const auto in = [&](std::int64_t x, std::int64_t y, std::int64_t w, std::int64_t h) {
		return Spot{static_cast<int>(x), static_cast<int>(y), static_cast<int>(w), static_cast<int>(h)}.has(*p);
	};
	const auto at = [](std::size_t k) { return static_cast<std::uint8_t>(k); };
	if (s.answerCursor()) {
		// YES/NO's window: its rows 16 high from the frame's tile under its top.
		for (std::uint8_t k = 0; k < 2; ++k) {
			if (in(kYesNoAt[0], kYesNoAt[1] + std::int64_t{kTileSize} + kRowH * k, pointing::kWidth - kYesNoAt[0], kRowH)) {
				return BoxSpot{Kind::Answer, k};
			}
		}
		return std::nullopt;
	}
	const std::int64_t windowW = (kMenuColumns + 2) * kTileSize;
	if (s.choosing()) {
		// The chooser's window, two rows of tiles inside its frame, in quarters: left, the middle half, right.
		if (!in(kMenuX, kMenuY, windowW, 4 * kTileSize)) {
			return std::nullopt;
		}
		const std::int64_t x = (*p)[0] - kMenuX;
		return BoxSpot{x < windowW / 4 ? Kind::ChooserLeft : x >= 3 * windowW / 4 ? Kind::ChooserRight : Kind::ChooserMiddle};
	}
	if (!s.menu().empty()) {
		for (std::size_t k = 0; k < s.menu().size(); ++k) {
			if (in(kMenuX, kMenuY + kTileSize + kRowH * static_cast<std::int64_t>(k), windowW, kRowH)) {
				return BoxSpot{Kind::MenuRow, at(k)};
			}
		}
		return std::nullopt;
	}
	const bool buttons = s.mode() >= BoxMode::Move;
	if (s.inParty()) {
		for (std::size_t k = 0; k < sim::boxes::kPartyLimit; ++k) {
			const std::int64_t x = kPartyX - kWordsX / 2 + kPartyColumnW * static_cast<std::int64_t>(k % kPartyColumns);
			if (in(x, kPartyY + kPartyRowH * static_cast<std::int64_t>(k / kPartyColumns), kPartyColumnW, kPartyRowH)) {
				return BoxSpot{Kind::Cursor, at(k)};
			}
		}
		if (buttons && in(kExitButtonX, kButtonY, kButtonW, kButtonH)) {
			return BoxSpot{Kind::Cursor, at(sim::boxes::kPartyLimit)};  // EXIT
		}
		return std::nullopt;
	}
	for (std::size_t k = 0; k < kBoxSlots; ++k) {
		if (in(kGridX + kCell * static_cast<std::int64_t>(k % kGridColumns),
			   kGridY + kCell * static_cast<std::int64_t>(k / kGridColumns), kCell, kCell)) {
			return BoxSpot{Kind::Cursor, at(k)};
		}
	}
	// The buttons, by the cursor's numbering after the slots: PARTY POKéMON, CLOSE, and compare's title.
	if (buttons && in(kPartyButtonX, kButtonY, kButtonW, kButtonH)) {
		return BoxSpot{Kind::Cursor, at(kBoxSlots)};
	}
	if (buttons && in(kCloseButtonX, kButtonY, kButtonW, kButtonH)) {
		return BoxSpot{Kind::Cursor, at(kBoxSlots + 1)};
	}
	if (s.mode() == BoxMode::Compare && in(kTitleX, 0, kGridX + kGridColumns * kCell - kTitleX, kGridY)) {
		return BoxSpot{Kind::Cursor, at(kBoxSlots + 2)};
	}
	return std::nullopt;
}

}  // namespace pt::apps
