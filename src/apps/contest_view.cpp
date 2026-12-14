#include "apps/contest_view.h"

#include <algorithm>
#include <array>

#include "apps/menu_draw.h"

namespace pt::apps {

namespace {

namespace sc = sim::contest;

// The picture's places, in pixels: one row of 24 for each entrant, the window's letters 8 in from its frame.
constexpr std::int64_t kRowTop = 24, kRowHeight = 24, kNumberX = 16, kBarX = 48, kBarWidth = 160, kBarHeight = 8;
constexpr std::int64_t kMovesTop = 16, kMoveRow = 16, kMoveX = 24, kCursorX = 8, kJudgesTop = 112, kJudgeX = 40,
					   kJudgeGap = 64, kVoltageWidth = 48;
constexpr std::uint32_t kWindowColumns = 30, kWindowRows = 22;
// The window's colours: ink 1 and shadow 2, the bars in the frame's colours.
constexpr std::size_t kInk = 1, kShadow = 2;
// 15-bit colours of the bars and steps: a step's value 0-4 from best to missed.
constexpr std::array<std::uint16_t, 5> kValueColors{0x03E0, 0x03E0, 0x03FF, 0x03FF, 0x001F};
constexpr std::uint16_t kBarColor = 0x7C00, kTrackColor = 0x4210, kPressColor = 0x0000;
constexpr std::int64_t kArrow = 6;  // an arrow's half width
constexpr int kVoltageFull = 50, kMostDanceDots = 64;

void fill(render::Picture &out, std::int64_t x, std::int64_t y, std::int64_t w, std::int64_t h, std::uint16_t color) {
	for (std::int64_t j = 0; j < h; ++j) {
		for (std::int64_t i = 0; i < w; ++i) {
			putPixel15(out, x + i, y + j, color);
		}
	}
}

// A triangle pointing the step's way (1-4: up, down, left, right), centred on (cx, cy).
void arrow(render::Picture &out, std::int64_t cx, std::int64_t cy, std::uint8_t direction, std::uint16_t color) {
	for (std::int64_t a = -kArrow; a <= kArrow; ++a) {
		for (std::int64_t b = -kArrow; b <= kArrow; ++b) {
			// `along` runs from the arrow's back (-kArrow) to its point (+kArrow).
			const std::int64_t along = direction == 1 ? -b : direction == 2 ? b : direction == 3 ? -a : a;
			const std::int64_t across = direction <= 2 ? a : b;
			if (2 * std::abs(across) <= kArrow - along) {
				putPixel15(out, cx + a, cy + b, color);
			}
		}
	}
}

struct Writer {
	const ContestLook &look;
	render::Picture &out;
	void text(std::span<const std::uint16_t> codes, std::int64_t x, std::int64_t y) const {
		writeLetters(out, *look.font, codes, x, y, look.menu->windowColors[kInk], look.menu->windowColors[kShadow]);
	}
	void number(int n, std::int64_t x, std::int64_t y) const {
		text(numberCodes(static_cast<std::uint32_t>(std::max(n, 0))), x, y);
	}
};

// Each entrant's row: its number and a bar of `values` against the best.
void bars(const Writer &w, const std::array<int, sc::kEntrants> &values) {
	const int best = std::max(1, *std::ranges::max_element(values));
	for (std::size_t k = 0; k < sc::kEntrants; ++k) {
		const std::int64_t y = kRowTop + kRowHeight * static_cast<std::int64_t>(k);
		w.number(static_cast<int>(k + 1), kNumberX, y);
		fill(w.out, kBarX, y + 4, kBarWidth, kBarHeight, kTrackColor);
		fill(w.out, kBarX, y + 4, kBarWidth * std::max(values[k], 0) / best, kBarHeight, kBarColor);
		w.number(values[k], kBarX + kBarWidth + 8, y);
	}
}

std::array<int, sc::kEntrants> row(const std::array<std::int16_t, sc::kEntrants> &scores) {
	std::array<int, sc::kEntrants> out{};
	std::ranges::copy(scores, out.begin());
	return out;
}

// The pass: each entrant's steps along the round, the lead's row marked, the frame so far as a line.
void dance(const Writer &w, const ContestScreen &screen) {
	const sc::Stage &stage = screen.stage();
	const std::int64_t frames = std::max<std::int64_t>(1, stage.tempo().roundFrames);
	const auto xOf = [&](std::int64_t frame) { return kBarX + kBarWidth * frame / frames; };
	for (std::size_t k = 0; k < sc::kEntrants; ++k) {
		const std::int64_t y = kRowTop + kRowHeight * static_cast<std::int64_t>(k);
		w.number(static_cast<int>(k + 1), kNumberX, y);
		fill(w.out, kBarX, y + 11, kBarWidth, 2, k == stage.lead() ? kBarColor : kTrackColor);
	}
	if (screen.part() == ContestPart::Dance) {
		fill(w.out, xOf(screen.passFrame()), kRowTop, 1, kRowHeight * sc::kEntrants, kBarColor);
		for (const sc::dance::Press &p : screen.presses()) {
			arrow(w.out, xOf(p.frame), kRowTop + 12, p.direction, kPressColor);
		}
		for (const sc::dance::Step &s : screen.computerSteps()) {
			if (s.frame <= screen.passFrame()) {
				const std::int64_t y = kRowTop + kRowHeight * static_cast<std::int64_t>(s.entrant % sc::kEntrants) + 12;
				arrow(w.out, xOf(s.frame), y, s.direction, kPressColor);
			}
		}
		return;
	}
	int shown = 0;
	for (const sc::dance::Step &s : screen.steps()) {
		if (++shown > kMostDanceDots) {
			break;
		}
		const std::int64_t y = kRowTop + kRowHeight * static_cast<std::int64_t>(s.entrant % sc::kEntrants) + 12;
		arrow(w.out, xOf(s.frame), y, s.direction, kValueColors[std::min<std::size_t>(s.value, kValueColors.size() - 1)]);
	}
}

// Choosing: the player's moves with the cursor (a move it may not show is left dim), then the judges' voltages.
void acting(const Writer &w, const ContestScreen &screen) {
	const sc::Stage &stage = screen.stage();
	const auto &moves = stage.entrants()[0].moves;
	for (std::size_t m = 0; m < moves.size(); ++m) {
		const std::int64_t y = kMovesTop + kMoveRow * static_cast<std::int64_t>(m);
		const std::uint16_t move = moves[m].move;
		if (move != 0 && move < w.look.moveNames.size()) {
			w.text(w.look.moveNames[move], kMoveX, y);
			if (!stage.mayShow(move)) {
				fill(w.out, kMoveX, y + 7, kBarWidth / 2, 1, kTrackColor);
			}
		}
	}
	w.text(std::array{kMenuCursor}, kCursorX, kMovesTop + kMoveRow * screen.moveSlot());
	const sc::acting::Round &round = stage.acting();
	for (std::size_t j = 0; j < sc::acting::kJudges; ++j) {
		const std::int64_t x = kJudgeX + kJudgeGap * static_cast<std::int64_t>(j);
		w.number(static_cast<int>(j + 1), x, kJudgesTop);
		fill(w.out, x - 8, kJudgesTop + 18, kVoltageWidth, kBarHeight, kTrackColor);
		fill(w.out, x - 8, kJudgesTop + 18, kVoltageWidth * std::max<int>(round.voltage[j], 0) / kVoltageFull, kBarHeight,
			 kBarColor);
		if (screen.part() == ContestPart::ActingJudge && j == screen.judge()) {
			w.text(std::array{kMenuCursor}, x - 12, kJudgesTop);
		}
	}
	w.number(round.turn + 1, kNumberX, kJudgesTop + 40);
}

}  // namespace

render::Picture contestPicture(const ContestLook &look, const ContestScreen &screen) {
	render::Picture out = blackScreen();
	pasteOpaque(out, menuWindow(*look.menu, kWindowColumns, kWindowRows), 0, 0);
	const Writer w{look, out};
	const sc::Stage &stage = screen.stage();
	switch (screen.part()) {
	case ContestPart::Visual:
		bars(w, row(stage.scores()[static_cast<std::size_t>(sc::Round::Visual)]));
		break;
	case ContestPart::DanceReady:
	case ContestPart::Dance:
	case ContestPart::DanceSeen:
		dance(w, screen);
		break;
	case ContestPart::ActingMove:
	case ContestPart::ActingJudge:
		acting(w, screen);
		break;
	case ContestPart::ActingSeen:
		bars(w, row(stage.scores()[static_cast<std::size_t>(sc::Round::Acting)]));
		break;
	case ContestPart::Results:
	case ContestPart::Over:
		bars(w, stage.result().totals);
		break;
	}
	return out;
}

}  // namespace pt::apps
