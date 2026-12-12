#include "apps/autograph_screen.h"

#include <algorithm>
#include <cstdlib>

namespace pt::apps {

namespace {

using input::Action;

// A rectangle of the bottom screen, half-open.
struct TouchRect {
	std::int32_t left = 0, top = 0, right = 0, bottom = 0;
	[[nodiscard]] bool holds(TouchPoint p) const { return p.x >= left && p.x < right && p.y >= top && p.y < bottom; }
};

// DONE and the questions' YES and NO (the common touch yes/no box at tile (25, 6)), by the explainer's reading
// (`likely`; menu_autograph.py's touches land in them).
constexpr TouchRect kDone{192, 150, 256, 190};
constexpr std::array<TouchRect, 2> kAnswers{{{200, 48, 248, 80}, {200, 88, 248, 120}}};
constexpr std::uint8_t kYes = 0, kNo = 1;

// The pen's ink, a square right of and below each point of the line (the explainer's reading; menu_autograph.py's
// strokes, `confirmed` with touches landing a pixel right of and below the harness's).
constexpr std::int32_t kBrush = 2, kBrushOffset = 1;
// The pen's sound: a move of at least kPenSoundMove pixels on an axis and at most kPenSoundMost on both, the first of
// a stroke or one that turns back on an axis (the explainer's reading, `likely`).
constexpr std::int32_t kPenSoundMove = 3, kPenSoundMost = 40;
constexpr std::int32_t kTileSide = 8, kTilesAcross = kCanvasWidth / kTileSide;
constexpr std::int32_t kPenStep = 2;  // the PC's pen, pixels a frame
constexpr std::int32_t kScreenWidth = 256, kScreenHeight = 192;

std::size_t byteOf(std::int32_t x, std::int32_t y) {
	const std::int32_t tile = (y / kTileSide) * kTilesAcross + x / kTileSide;
	return static_cast<std::size_t>(tile * kTileSide + y % kTileSide);
}

void ink(AutographCanvas &canvas, std::int32_t x, std::int32_t y) {
	if (x >= 0 && x < kCanvasWidth && y >= 0 && y < kCanvasHeight) {
		std::uint8_t &byte = canvas[byteOf(x, y)];
		byte = static_cast<std::uint8_t>(byte | 1U << static_cast<unsigned>(x % kTileSide));
	}
}

// The line from `from` to `to` in the canvas's pixels, Bresenham's: a point for each step along its longer side, the
// other side stepping once the error, starting at half the longer side's length, falls below 0; the brush at each
// (the explainer's reading; menu_autograph.py's strokes of five slopes and ways, `confirmed` byte for byte).
void line(AutographCanvas &canvas, TouchPoint from, TouchPoint to) {
	const std::int32_t dx = std::abs(to.x - from.x), dy = std::abs(to.y - from.y);
	const std::int32_t sx = to.x < from.x ? -1 : 1, sy = to.y < from.y ? -1 : 1;
	const bool alongX = dx >= dy;
	const std::int32_t longer = alongX ? dx : dy, shorter = alongX ? dy : dx;
	TouchPoint at = from;
	std::int32_t error = longer / 2;
	for (std::int32_t i = 0; i <= longer; ++i) {
		for (std::int32_t by = 0; by < kBrush; ++by) {
			for (std::int32_t bx = 0; bx < kBrush; ++bx) {
				ink(canvas, at.x + kBrushOffset + bx, at.y + kBrushOffset + by);
			}
		}
		error -= shorter;
		if (error < 0) {
			(alongX ? at.y : at.x) += alongX ? sy : sx;
			error += longer;
		}
		(alongX ? at.x : at.y) += alongX ? sx : sy;
	}
}

bool began(const AutographScreen &screen, std::optional<TouchPoint> touch) { return touch && !screen.last; }

void enter(AutographScreen &screen, AutographStage stage) {
	screen.stage = stage;
	screen.frames = 0;
	screen.button.reset();
}

void opening(AutographScreen &screen, std::optional<TouchPoint>) {
	if (screen.frames == 1) {
		screen.sounds.push_back(kAutographOpenSound);
	}
	if (screen.frames >= kAutographOpenFrames) {
		enter(screen, AutographStage::Drawing);
	}
}

// Touches draw from the last frame's point; a touch that begins on DONE asks whether the autograph is right.
void drawing(AutographScreen &screen, std::optional<TouchPoint> touch) {
	if (began(screen, touch) && kDone.holds(*touch)) {
		screen.sounds.push_back(kAutographDoneSound);
		enter(screen, AutographStage::Asking);
		return;
	}
	if (touch && screen.last) {
		const TouchPoint from{screen.last->x - kCanvasX, screen.last->y - kCanvasY};
		const TouchPoint to{touch->x - kCanvasX, touch->y - kCanvasY};
		line(screen.canvas, from, to);
		screen.painted = true;
		const std::int32_t dx = to.x - from.x, dy = to.y - from.y;
		const std::int32_t most = std::max(std::abs(dx), std::abs(dy));
		if (most >= kPenSoundMove && std::abs(dx) <= kPenSoundMost && std::abs(dy) <= kPenSoundMost) {
			const TouchPoint way{dx < 0 ? -1 : 1, dy < 0 ? -1 : 1};
			if (!screen.penWay || *screen.penWay != way) {
				screen.sounds.push_back(kAutographPenSound);
			}
			screen.penWay = way;
		}
	} else if (!touch) {
		screen.penWay.reset();  // a stroke ended (`guess`)
	}
}

// A question: its buttons take a touch once it is printed, and the touched one's answer takes effect when its
// press has shown.
void question(AutographScreen &screen, std::optional<TouchPoint> touch, AutographStage yes, AutographStage no,
			  bool clears) {
	if (!screen.button && screen.frames >= autographAskFrames(screen) && began(screen, touch)) {
		for (std::uint8_t b = 0; b < kAnswers.size(); ++b) {
			if (kAnswers[b].holds(*touch)) {
				screen.button = b;
				screen.pressedFrames = 0;
				screen.sounds.push_back(kAutographButtonSound);
			}
		}
		return;
	}
	if (screen.button && ++screen.pressedFrames >= kAutographPressFrames) {
		const bool yesChosen = *screen.button == kYes;
		if (yesChosen && clears) {
			screen.canvas.fill(0);
			screen.painted = true;
		}
		enter(screen, yesChosen ? yes : no);
	}
}

void asking(AutographScreen &screen, std::optional<TouchPoint> touch) {
	question(screen, touch, AutographStage::Closing, AutographStage::Redo, false);
}

void redo(AutographScreen &screen, std::optional<TouchPoint> touch) {
	question(screen, touch, AutographStage::Drawing, AutographStage::Drawing, true);
}

void closing(AutographScreen &screen, std::optional<TouchPoint>) {
	if (screen.frames >= kAutographCloseFrames) {
		enter(screen, AutographStage::Closed);
	}
}

void closed(AutographScreen &, std::optional<TouchPoint>) {}

using Handler = void (*)(AutographScreen &, std::optional<TouchPoint>);
constexpr std::array<Handler, 6> kHandlers{opening, drawing, asking, redo, closing, closed};

}  // namespace

bool canvasInk(const AutographCanvas &canvas, std::int32_t x, std::int32_t y) {
	return x >= 0 && x < kCanvasWidth && y >= 0 && y < kCanvasHeight &&
		   ((unsigned{canvas[byteOf(x, y)]} >> static_cast<unsigned>(x % kTileSide)) & 1U) != 0;
}

std::uint32_t autographAskFrames(const AutographScreen &screen) {
	const std::uint32_t letters = screen.letters[screen.stage == AutographStage::Redo ? 1 : 0];
	return kAutographPrintedFrames + std::uint32_t{screen.letterFrames} * letters;
}

void stepAutograph(AutographScreen &screen, std::optional<TouchPoint> touch) {
	screen.sounds.clear();
	++screen.frames;
	kHandlers[static_cast<std::size_t>(screen.stage)](screen, touch);
	screen.last = touch;
}

void stepAutographPen(AutographScreen &screen, const input::Actions &pressed, const input::Actions &held) {
	const auto axis = [&](Action less, Action more) {
		return (input::has(held, more) ? kPenStep : 0) - (input::has(held, less) ? kPenStep : 0);
	};
	screen.pen.x = std::clamp(screen.pen.x + axis(Action::Left, Action::Right), 0, kScreenWidth - 1);
	screen.pen.y = std::clamp(screen.pen.y + axis(Action::Up, Action::Down), 0, kScreenHeight - 1);
	std::optional<TouchPoint> touch;
	if (input::has(pressed, Action::Menu) && screen.stage == AutographStage::Drawing) {
		screen.last.reset();  // a new touch, wherever the pen was
		touch = TouchPoint{kDone.left, kDone.top};
	} else if (input::has(held, Action::Confirm)) {
		touch = screen.pen;
	}
	stepAutograph(screen, touch);
}

}  // namespace pt::apps
