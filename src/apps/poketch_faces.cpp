// The Pokétch apps' faces and buttons (docs/design/poketch.md, The panel), one entry per app in appPanel's table.

#include "apps/poketch_parts.h"

#include <cmath>
#include <cstdlib>
#include <numbers>
#include <string>

#include "apps/menu_draw.h"
#include "apps/naming_screen.h"

namespace pt::apps {

namespace {

constexpr std::int64_t kCalculatorLimit = 10'000'000'000;  // 10^kCalculatorDigits

void work(Calculator &c) {
	const std::int64_t a = c.held, b = c.shown;
	std::int64_t r = b;
	switch (c.op) {
	case '+': r = a + b; break;
	case '-': r = a - b; break;
	case '*': r = (a != 0 && std::llabs(b) >= kCalculatorLimit / std::llabs(a) + 1) ? kCalculatorLimit : a * b; break;
	case '/':
		if (b == 0) {
			c.error = true;
			return;
		}
		r = a / b;
		break;
	default: break;
	}
	if (std::llabs(r) >= kCalculatorLimit) {
		c.error = true;
		return;
	}
	c.shown = r;
}

}  // namespace

void press(Calculator &c, char button) {
	if (button == 'C') {
		c = {};
		return;
	}
	if (c.error) {
		return;
	}
	if (button >= '0' && button <= '9') {
		const std::int64_t d = button - '0';
		if (c.fresh) {
			c.shown = d;
			c.fresh = false;
		} else if (std::llabs(c.shown) * 10 < kCalculatorLimit) {
			c.shown = c.shown < 0 ? c.shown * 10 - d : c.shown * 10 + d;
		}
		return;
	}
	if (c.op != 0 && !c.fresh) {
		work(c);
	}
	if (button == '=') {
		c.op = 0;
	} else {
		c.held = c.shown;
		c.op = button;
	}
	c.fresh = true;
}

namespace poketch_parts {

void fill(render::Picture &out, int x0, int y0, int w, int h, std::uint16_t c) {
	for (int y = y0; y < y0 + h; ++y) {
		for (int x = x0; x < x0 + w; ++x) {
			putPixel15(out, x, y, c);
		}
	}
}

// Segments a-g as usual: top, upper right, lower right, bottom, lower left, upper left, middle.
constexpr std::array<std::uint8_t, 10> kSegments{0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};

void digit(render::Picture &out, int x, int y, std::uint8_t value, int scale) {
	const std::uint8_t on = kSegments[value % kSegments.size()];
	const int w = kDigitWidth * scale / 2, h = kDigitHeight * scale / 2, s = std::max(1, kStroke * scale / 2);
	const int half = h / 2;
	const auto lit = [&](int bit) { return (on >> bit & 1) != 0; };
	if (lit(0)) fill(out, x, y, w, s, kMark);
	if (lit(1)) fill(out, x + w - s, y, s, half, kMark);
	if (lit(2)) fill(out, x + w - s, y + half, s, h - half, kMark);
	if (lit(3)) fill(out, x, y + h - s, w, s, kMark);
	if (lit(4)) fill(out, x, y + half, s, h - half, kMark);
	if (lit(5)) fill(out, x, y, s, half, kMark);
	if (lit(6)) fill(out, x, y + half - s / 2, w, s, kMark);
}

std::vector<std::uint16_t> plain(std::string_view words) {
	std::vector<std::uint16_t> out;
	for (const char c : words) {
		if (const auto code = typedCode(static_cast<unsigned char>(c))) {
			out.push_back(*code);
		}
	}
	return out;
}

void steer(std::uint8_t &cursor, const Buttons &b, const input::Actions &pressed) {
	using input::Action;
	int k = cursor;
	if (input::has(pressed, Action::Left) && k % b.columns > 0) {
		--k;
	}
	if (input::has(pressed, Action::Right) && k % b.columns + 1 < b.columns) {
		++k;
	}
	if (input::has(pressed, Action::Up) && k >= b.columns) {
		k -= b.columns;
	}
	if (input::has(pressed, Action::Down) && k + b.columns < b.count()) {
		k += b.columns;
	}
	cursor = static_cast<std::uint8_t>(k);
}

PoketchAsk stepButtons(PoketchScreen &screen, const AppPanel &app, const input::Actions &pressed, const Mouse &mouse) {
	if (mouse.at) {
		if (const auto button = app.buttons.at((*mouse.at)[0], (*mouse.at)[1])) {
			if (mouse.moved || mouse.clicked) {
				screen.button = static_cast<std::uint8_t>(*button);
			}
			if (mouse.clicked) {
				return app.press(screen, *button);
			}
		}
	}
	steer(screen.button, app.buttons, pressed);
	if (input::has(pressed, input::Action::Confirm)) {
		return app.press(screen, screen.button);
	}
	return {};
}

std::vector<std::uint16_t> clipped(const formats::Font &font, std::vector<std::uint16_t> codes, int width) {
	while (!codes.empty() && lettersWidth(font, codes) > width) {
		codes.pop_back();
	}
	return codes;
}

std::optional<int> Buttons::at(int px, int py) const {
	for (int k = 0; k < count(); ++k) {
		if (px >= x(k) && px < x(k) + width && py >= y(k) && py < y(k) + height) {
			return k;
		}
	}
	return std::nullopt;
}

namespace {

// The buttons, the focus cursor's one outlined when the panel has focus.
void drawButtons(render::Picture &out, const formats::Font &font, const Buttons &b, const PoketchScreen &screen,
				 std::span<const std::string_view> labels) {
	for (int k = 0; k < b.count(); ++k) {
		if (screen.focused && k == screen.button) {
			fill(out, b.x(k) - 1, b.y(k) - 1, b.width + 2, b.height + 2, kFocusEdge);
		}
		fill(out, b.x(k), b.y(k), b.width, b.height, kKey);
		if (static_cast<std::size_t>(k) < labels.size()) {
			const auto codes = plain(labels[static_cast<std::size_t>(k)]);
			const int x = b.x(k) + (b.width - static_cast<int>(lettersWidth(font, codes))) / 2;
			writeLetters(out, font, codes, x, b.y(k) - 1, kMark, kKey);
		}
	}
}

// Seven-segment digits of `value`, `count` of them with leading zeros, centred across the face at `y`.
void digits(render::Picture &out, std::uint32_t value, int count, int gap, int y) {
	const int width = count * kDigitWidth + (count - 1) * gap;
	int x = kFaceLeft + (kFaceWidth - width) / 2;
	for (int k = count - 1; k >= 0; --k) {
		std::uint32_t place = 1;
		for (int p = 0; p < k; ++p) {
			place *= 10;
		}
		digit(out, x, y, static_cast<std::uint8_t>(value / place % 10));
		x += kDigitWidth + gap;
	}
}

// 0, the digital watch: the hour and minute, HH:MM, in the middle of the face.
void digitalWatch(render::Picture &out, const formats::Font &, const PoketchScreen &, const script::watch::Watch &,
				  const PoketchText &text) {
	constexpr int kColon = 6;
	const int width = 4 * kDigitWidth + 3 * kDigitGap + kColon;
	int x = kFaceLeft + (kFaceWidth - width) / 2;
	const int y = kFaceTop + (kFaceHeight - kDigitHeight) / 2;
	const std::array<std::uint8_t, 4> values{static_cast<std::uint8_t>(text.now.hour / 10),
											 static_cast<std::uint8_t>(text.now.hour % 10),
											 static_cast<std::uint8_t>(text.now.minute / 10),
											 static_cast<std::uint8_t>(text.now.minute % 10)};
	for (std::size_t k = 0; k < values.size(); ++k) {
		digit(out, x, y, values[k]);
		x += kDigitWidth + kDigitGap;
		if (k == 1) {
			fill(out, x, y + kDigitHeight / 3 - 1, kStroke, kStroke, kMark);
			fill(out, x, y + 2 * kDigitHeight / 3 - 1, kStroke, kStroke, kMark);
			x += kColon;
		}
	}
}

// 1, the calculator: the display over its sixteen buttons.
constexpr Buttons kCalculatorKeys{4, 4, 7, 42, 18, 14, 3};
constexpr int kDisplayTop = 23, kDisplayHeight = 15;

void calculator(render::Picture &out, const formats::Font &font, const PoketchScreen &screen, const script::watch::Watch &,
				const PoketchText &) {
	fill(out, kFaceLeft + 2, kDisplayTop, kFaceWidth - 4, kDisplayHeight, kKey);
	const std::string shown = screen.calculator.error ? "E" : std::to_string(screen.calculator.shown);
	const auto codes = plain(shown);
	writeLetters(out, font, codes, kFaceLeft + kFaceWidth - 4 - lettersWidth(font, codes), kDisplayTop - 1, kMark, kKey);
	static constexpr std::array<std::string_view, 16> kLabels{"7", "8", "9", "/", "4", "5", "6", "x",
															  "1", "2", "3", "-", "0", "C", "=", "+"};
	drawButtons(out, font, kCalculatorKeys, screen, kLabels);
}

PoketchAsk calculatorPress(PoketchScreen &screen, int button) {
	press(screen.calculator, kCalculatorButtons[static_cast<std::size_t>(button) % kCalculatorButtons.size()]);
	return {};
}

// 2, the memo pad: the drawing, each dot kMemoDot pixels, over PEN, ERASER and CLEAR.
constexpr int kMemoDot = 2, kMemoLeft = 8, kMemoTop = 22;
constexpr int kMemoWidth = static_cast<int>(kMemoColumns) * kMemoDot, kMemoHeight = static_cast<int>(kMemoRows) * kMemoDot;
constexpr Buttons kMemoKeys{3, 1, 8, 92, 24, 14, 4};
enum MemoButton : std::uint8_t { kPen, kEraser, kClear };

void memoPad(render::Picture &out, const formats::Font &font, const PoketchScreen &screen, const script::watch::Watch &,
			 const PoketchText &) {
	const Memo &memo = screen.memo;
	fill(out, kMemoLeft - 1, kMemoTop - 1, kMemoWidth + 2, kMemoHeight + 2, screen.focused && memo.onDrawing ? kFocusEdge : kKey);
	fill(out, kMemoLeft, kMemoTop, kMemoWidth, kMemoHeight, kFace);
	for (std::size_t y = 0; y < kMemoRows; ++y) {
		for (std::size_t x = 0; x < kMemoColumns; ++x) {
			if (memo.dot(x, y)) {
				fill(out, kMemoLeft + kMemoDot * static_cast<int>(x), kMemoTop + kMemoDot * static_cast<int>(y), kMemoDot,
					 kMemoDot, kMark);
			}
		}
	}
	if (screen.focused && memo.onDrawing) {
		fill(out, kMemoLeft + kMemoDot * memo.penX, kMemoTop + kMemoDot * memo.penY, kMemoDot, kMemoDot, kFocusEdge);
	}
	static constexpr std::array<std::string_view, 3> kLabels{"PEN", "ERASE", "CLEAR"};
	drawButtons(out, font, kMemoKeys, screen, kLabels);
	// The tool in use is marked under its button.
	const int tool = memo.eraser ? kEraser : kPen;
	fill(out, kMemoKeys.x(tool), kMemoKeys.y(tool) + kMemoKeys.height + 1, kMemoKeys.width, 1, kMark);
}

void mark(Memo &memo, std::size_t x, std::size_t y) { memo.dots.set(y * kMemoColumns + x, !memo.eraser); }

PoketchAsk memoPress(PoketchScreen &screen, int button) {
	Memo &memo = screen.memo;
	if (button == kClear) {
		memo.dots.reset();
	} else {
		memo.eraser = button == kEraser;
	}
	return {};
}

PoketchAsk stepMemo(PoketchScreen &screen, const AppPanel &app, const input::Actions &pressed, const Mouse &mouse) {
	using input::Action;
	Memo &memo = screen.memo;
	if (mouse.at && (mouse.held || mouse.clicked)) {
		const int x = (*mouse.at)[0] - kMemoLeft, y = (*mouse.at)[1] - kMemoTop;
		if (x >= 0 && y >= 0 && x < kMemoWidth && y < kMemoHeight) {
			mark(memo, static_cast<std::size_t>(x / kMemoDot), static_cast<std::size_t>(y / kMemoDot));
			return {};
		}
	}
	if (!memo.onDrawing) {
		if (input::has(pressed, Action::Up)) {
			memo.onDrawing = true;
			return {};
		}
		return stepButtons(screen, app, pressed, mouse);
	}
	if (input::has(pressed, Action::Left) && memo.penX > 0) {
		--memo.penX;
	}
	if (input::has(pressed, Action::Right) && memo.penX + 1u < kMemoColumns) {
		++memo.penX;
	}
	if (input::has(pressed, Action::Up) && memo.penY > 0) {
		--memo.penY;
	}
	if (input::has(pressed, Action::Down)) {
		if (memo.penY + 1u < kMemoRows) {
			++memo.penY;
		} else {
			memo.onDrawing = false;
		}
	}
	if (input::has(pressed, Action::Confirm)) {
		mark(memo, memo.penX, memo.penY);
	}
	return {};
}

// 3, the pedometer: the steps in five digits, over the button that sets them to 0.
constexpr Buttons kPedometerKeys{1, 1, 28, 92, 40, 14, 0};
constexpr int kPedometerDigits = 5, kPedometerGap = 2;

void pedometer(render::Picture &out, const formats::Font &font, const PoketchScreen &screen,
			   const script::watch::Watch &watch, const PoketchText &) {
	digits(out, watch.steps, kPedometerDigits, kPedometerGap, kFaceTop + 24);
	static constexpr std::array<std::string_view, 1> kLabels{"RESET"};
	drawButtons(out, font, kPedometerKeys, screen, kLabels);
}

PoketchAsk pedometerPress(PoketchScreen &, int) { return {.resetSteps = true}; }

// 4, the Pokémon list: each member's name, an HP bar coloured by what is left, and a mark for a held item.
constexpr int kBarLeft = 50, kBarWidth = 30, kBarHeight = 4, kItemMark = 3;
// The bar is kHpMid at or below half, kHpLow at or below a fifth (our own thresholds).
constexpr std::uint32_t kMidParts = 2, kLowParts = 5;

void pokemonList(render::Picture &out, const formats::Font &font, const PoketchScreen &, const script::watch::Watch &,
				 const PoketchText &text) {
	for (std::size_t k = 0; k < text.party.size() && k < 6; ++k) {
		const PoketchMember &m = text.party[k];
		const int y = kRowTop + kRowHeight * static_cast<int>(k);
		writeLetters(out, font, m.egg ? plain("EGG") : m.name, kFaceLeft + 2, y - 2, kMark, kFace);
		if (!m.egg && m.maxHp > 0) {
			const int filled = kBarWidth * m.hp / m.maxHp;
			const std::uint16_t colour = m.hp * kLowParts <= m.maxHp   ? kHpLow
										 : m.hp * kMidParts <= m.maxHp ? kHpMid
																	   : kHpHigh;
			fill(out, kBarLeft, y + 6, kBarWidth, kBarHeight, kKey);
			fill(out, kBarLeft, y + 6, filled, kBarHeight, colour);
		}
		if (m.item) {
			fill(out, kBarLeft + kBarWidth + 3, y + 6, kItemMark, kItemMark, kMark);
		}
	}
}

// 5, the friendship checker: each member's name; a press on one shows its mood beside it, as marks: one to three in
// the happy colour, one to three in the unhappy colour, or one plain mark for neutral. Letting go of a touched picture
// makes the DS draw a pair of random numbers, which the game makes.
constexpr Buttons kFriendshipRows{1, 6, kFaceLeft, kRowTop - 1, kFaceWidth, kRowHeight - 2, 2};
constexpr int kMoodLeft = 60, kMoodMark = 4, kMoodGap = 2;
constexpr std::uint8_t kDriftDraws = 2;

void friendshipChecker(render::Picture &out, const formats::Font &font, const PoketchScreen &screen,
					   const script::watch::Watch &, const PoketchText &text) {
	for (std::size_t k = 0; k < text.party.size() && k < 6; ++k) {
		const PoketchMember &m = text.party[k];
		const int y = kRowTop + kRowHeight * static_cast<int>(k);
		if (screen.focused && static_cast<int>(k) == screen.button) {
			fill(out, kFaceLeft, y - 1, 2, kRowHeight - 2, kFocusEdge);
		}
		writeLetters(out, font, m.egg ? plain("EGG") : m.name, kFaceLeft + 4, y - 2, kMark, kFace);
		if (screen.mood != k || m.egg) {
			continue;
		}
		const std::uint8_t mood = moodOf(m.friendship);
		const int marks = mood == kNeutralMood ? 1 : std::abs(mood - kNeutralMood);
		const std::uint16_t colour = mood > kNeutralMood ? kHpHigh : mood < kNeutralMood ? kHpLow : kKey;
		for (int n = 0; n < marks; ++n) {
			fill(out, kMoodLeft + n * (kMoodMark + kMoodGap), y + 4, kMoodMark, kMoodMark, colour);
		}
	}
}

PoketchAsk friendshipPress(PoketchScreen &screen, int member) {
	screen.mood = static_cast<std::uint8_t>(member);
	return {.draws = kDriftDraws};
}

// 8, the Day-Care checker: each Pokémon in the Day Care with its level, and EGG when one waits.
constexpr int kLevelLeft = 64, kEggTop = kFaceTop + 64;

void dayCareChecker(render::Picture &out, const formats::Font &font, const PoketchScreen &, const script::watch::Watch &,
					const PoketchText &text) {
	for (std::size_t k = 0; k < text.dayCare.size() && k < 2; ++k) {
		const PoketchBoarder &b = text.dayCare[k];
		const int y = kRowTop + 2 * kRowHeight * static_cast<int>(k);
		writeLetters(out, font, clipped(font, b.name, kLevelLeft - kFaceLeft - 6), kFaceLeft + 2, y, kMark, kFace);
		auto level = plain("L");
		const auto number = numberCodes(b.level);
		level.insert(level.end(), number.begin(), number.end());
		writeLetters(out, font, level, kLevelLeft, y, kMark, kFace);
	}
	if (text.dayCareEgg) {
		writeLetters(out, font, plain("EGG"), kFaceLeft + 2, kEggTop, kMark, kFace);
	}
}

// 9, the Pokémon history: the twelve records' species, newest first as kept, in two columns of six.
constexpr int kHistoryColumn = kFaceWidth / 2;
constexpr std::size_t kHistoryRows = script::watch::kHistoryRecords / 2;

void pokemonHistory(render::Picture &out, const formats::Font &font, const PoketchScreen &,
					const script::watch::Watch &watch, const PoketchText &text) {
	for (std::size_t k = 0; k < watch.history.size(); ++k) {
		const std::uint16_t species = watch.history[k].species;
		if (species == 0 || species >= text.speciesNames.size()) {
			continue;
		}
		const int x = kFaceLeft + 2 + kHistoryColumn * static_cast<int>(k / kHistoryRows);
		const int y = kRowTop + kRowHeight * static_cast<int>(k % kHistoryRows);
		writeLetters(out, font, clipped(font, text.speciesNames[species], kHistoryColumn - 4), x, y - 2, kMark, kFace);
	}
}

// 13, the link searcher: it looks for other players by wireless, which this engine does not have, so it finds none.
void linkSearcher(render::Picture &out, const formats::Font &font, const PoketchScreen &, const script::watch::Watch &,
				  const PoketchText &) {
	writeLetters(out, font, plain("NO ONE NEARBY"), kFaceLeft + 4, kFaceTop + kFaceHeight / 2 - 8, kMark, kFace);
}

// 16, the calendar: the month's days in weeks from Sunday; a marked day filled, today outlined.
constexpr Buttons kCalendarDays{kCalendarColumns, kCalendarRows, 7, 24, 11, 11, 1};

// The day in calendar cell `cell` of now's month, or 0 outside it.
std::uint8_t dayAt(const sim::clock::Moment &now, int cell) {
	const int day = cell - firstWeekday(now) + 1;
	return day >= 1 && day <= daysIn(now) ? static_cast<std::uint8_t>(day) : 0;
}

void calendar(render::Picture &out, const formats::Font &font, const PoketchScreen &screen,
			  const script::watch::Watch &watch, const PoketchText &text) {
	const bool thisMonth = watch.month == text.now.month;
	for (int cell = 0; cell < kCalendarDays.count(); ++cell) {
		const std::uint8_t day = dayAt(text.now, cell);
		if (day == 0) {
			continue;
		}
		const int x = kCalendarDays.x(cell), y = kCalendarDays.y(cell);
		const bool marked = thisMonth && ((watch.days >> (day - 1u)) & 1u) != 0;
		if (day == text.now.day || (screen.focused && cell == screen.button)) {
			fill(out, x - 1, y - 1, kCalendarDays.width + 2, kCalendarDays.height + 2,
				 screen.focused && cell == screen.button ? kFocusEdge : kHpHigh);
		}
		fill(out, x, y, kCalendarDays.width, kCalendarDays.height, marked ? kMark : kKey);
		writeLetters(out, font, numberCodes(day), x, y - 3, marked ? kFace : kMark, marked ? kMark : kKey);
	}
}

PoketchAsk calendarPress(PoketchScreen &screen, int cell) { return {.markDay = dayAt(screen.today, cell)}; }

// 10, the counter: four digits over the button that counts one.
constexpr Buttons kCountKey{1, 1, 28, 92, 40, 14, 0};
constexpr int kCounterDigits = 4;

void counter(render::Picture &out, const formats::Font &font, const PoketchScreen &screen, const script::watch::Watch &,
			 const PoketchText &) {
	digits(out, screen.counter, kCounterDigits, kDigitGap, kFaceTop + 24);
	static constexpr std::array<std::string_view, 1> kLabels{"COUNT"};
	drawButtons(out, font, kCountKey, screen, kLabels);
}

PoketchAsk counterPress(PoketchScreen &screen, int) {
	screen.counter = screen.counter >= kCounterLimit ? 0 : static_cast<std::uint16_t>(screen.counter + 1);
	return {};
}

// 14, the coin toss: the coin, filled for heads and a ring for tails, over the button that asks the game to toss.
constexpr Buttons kTossKey{1, 1, 28, 92, 40, 14, 0};
constexpr int kCoinRadius = 22, kCoinRing = 3, kCoinY = kFaceTop + 38;

void disc(render::Picture &out, int cx, int cy, int r, std::uint16_t c) {
	for (int y = -r; y <= r; ++y) {
		for (int x = -r; x <= r; ++x) {
			if (x * x + y * y <= r * r) {
				fill(out, cx + x, cy + y, 1, 1, c);
			}
		}
	}
}

void coinToss(render::Picture &out, const formats::Font &font, const PoketchScreen &screen, const script::watch::Watch &,
			  const PoketchText &) {
	const int cx = kFaceLeft + kFaceWidth / 2;
	disc(out, cx, kCoinY, kCoinRadius, kMark);
	if (!screen.heads.value_or(true)) {
		disc(out, cx, kCoinY, kCoinRadius - kCoinRing, kFace);
	}
	static constexpr std::array<std::string_view, 1> kLabels{"TOSS"};
	drawButtons(out, font, kTossKey, screen, kLabels);
}

PoketchAsk coinPress(PoketchScreen &, int) { return {.toss = true}; }

// 11, the analog watch: a dial with twelve marks, the hour hand and the minute hand, from the face's middle.
constexpr int kDialX = kFaceLeft + kFaceWidth / 2, kDialY = kFaceTop + kFaceHeight / 2, kDialRadius = 38;
constexpr int kMinuteHand = 30, kHourHand = 18, kHourMark = 3;
constexpr int kMinutesAround = 60, kHoursAround = 12;

// The point `length` from the dial's middle at `turns` of a full turn clockwise from twelve.
std::array<int, 2> onDial(double turns, int length) {
	const double angle = turns * 2 * std::numbers::pi;
	return {kDialX + static_cast<int>(std::lround(std::sin(angle) * length)),
			kDialY - static_cast<int>(std::lround(std::cos(angle) * length))};
}

// A line two pixels wide from the dial's middle to `to`.
void hand(render::Picture &out, std::array<int, 2> to) {
	const int dx = to[0] - kDialX, dy = to[1] - kDialY;
	const int steps = std::max(std::abs(dx), std::abs(dy));
	for (int k = 0; k <= steps; ++k) {
		const int x = kDialX + (steps == 0 ? 0 : dx * k / steps), y = kDialY + (steps == 0 ? 0 : dy * k / steps);
		fill(out, x, y, 2, 2, kMark);
	}
}

void analogWatch(render::Picture &out, const formats::Font &, const PoketchScreen &, const script::watch::Watch &,
				 const PoketchText &text) {
	for (int h = 0; h < kHoursAround; ++h) {
		const auto at = onDial(static_cast<double>(h) / kHoursAround, kDialRadius - kHourMark);
		fill(out, at[0] - 1, at[1] - 1, kHourMark, kHourMark, kMark);
	}
	const int minute = text.now.minute % kMinutesAround;
	hand(out, onDial(static_cast<double>(minute) / kMinutesAround, kMinuteHand));
	hand(out, onDial((text.now.hour % kHoursAround + static_cast<double>(minute) / kMinutesAround) / kHoursAround, kHourHand));
}

// 18, the roulette: a dial with an arrow at its angle, over the button that starts it and asks to stop it.
constexpr Buttons kSpinKey{1, 1, 28, 92, 40, 14, 0};
constexpr int kRouletteY = kFaceTop + 36, kRouletteRadius = 30, kArrow = 26;

void roulette(render::Picture &out, const formats::Font &font, const PoketchScreen &screen, const script::watch::Watch &,
			  const PoketchText &) {
	const int cx = kFaceLeft + kFaceWidth / 2;
	disc(out, cx, kRouletteY, kRouletteRadius, kKey);
	const double angle = static_cast<double>(screen.roulette.angle) / kRouletteTurn * 2 * std::numbers::pi;
	const int dx = static_cast<int>(std::lround(std::sin(angle) * kArrow));
	const int dy = -static_cast<int>(std::lround(std::cos(angle) * kArrow));
	const int steps = std::max({std::abs(dx), std::abs(dy), 1});
	for (int k = 0; k <= steps; ++k) {
		fill(out, cx + dx * k / steps - 1, kRouletteY + dy * k / steps - 1, 3, 3, kMark);
	}
	const bool resting = screen.roulette.phase == Roulette::Phase::Resting;
	const std::array<std::string_view, 1> labels{resting ? "SPIN" : "STOP"};
	drawButtons(out, font, kSpinKey, screen, labels);
}

PoketchAsk roulettePress(PoketchScreen &screen, int) {
	Roulette &r = screen.roulette;
	if (r.phase == Roulette::Phase::Resting) {
		r.phase = Roulette::Phase::Spinning;
		return {};
	}
	return r.phase == Roulette::Phase::Spinning ? PoketchAsk{.stopSpin = true} : PoketchAsk{};
}

// By app number; the others are not built yet (poketch.md, Order of work).
const std::array<AppPanel, script::watch::kApps> kPanels = [] {
	std::array<AppPanel, script::watch::kApps> out{};
	using App = script::watch::App;
	out[static_cast<std::size_t>(App::DigitalWatch)] = {digitalWatch, {}, nullptr, nullptr};
	out[static_cast<std::size_t>(App::Calculator)] = {calculator, kCalculatorKeys, calculatorPress, stepButtons};
	out[static_cast<std::size_t>(App::MemoPad)] = {memoPad, kMemoKeys, memoPress, stepMemo};
	out[static_cast<std::size_t>(App::Pedometer)] = {pedometer, kPedometerKeys, pedometerPress, stepButtons};
	out[static_cast<std::size_t>(App::PokemonList)] = {pokemonList, {}, nullptr, nullptr};
	out[static_cast<std::size_t>(App::FriendshipChecker)] = {friendshipChecker, kFriendshipRows, friendshipPress, stepButtons};
	out[static_cast<std::size_t>(App::DayCareChecker)] = {dayCareChecker, {}, nullptr, nullptr};
	out[static_cast<std::size_t>(App::PokemonHistory)] = {pokemonHistory, {}, nullptr, nullptr};
	out[static_cast<std::size_t>(App::LinkSearcher)] = {linkSearcher, {}, nullptr, nullptr};
	out[static_cast<std::size_t>(App::Counter)] = {counter, kCountKey, counterPress, stepButtons};
	out[static_cast<std::size_t>(App::AnalogWatch)] = {analogWatch, {}, nullptr, nullptr};
	out[static_cast<std::size_t>(App::CoinToss)] = {coinToss, kTossKey, coinPress, stepButtons};
	out[static_cast<std::size_t>(App::Calendar)] = {calendar, kCalendarDays, calendarPress, stepButtons};
	out[static_cast<std::size_t>(App::Roulette)] = {roulette, kSpinKey, roulettePress, stepButtons};
	out[static_cast<std::size_t>(App::KitchenTimer)] = kitchenTimerPanel();
	out[static_cast<std::size_t>(App::DotArtist)] = dotArtistPanel();
	out[static_cast<std::size_t>(App::MoveTester)] = moveTesterPanel();
	out[static_cast<std::size_t>(App::TrainerCounter)] = trainerCounterPanel();
	out[static_cast<std::size_t>(App::MatchupChecker)] = matchupCheckerPanel();
	out[static_cast<std::size_t>(App::DowsingMachine)] = dowsingPanel();
	out[static_cast<std::size_t>(App::BerrySearcher)] = berrySearcherPanel();
	out[static_cast<std::size_t>(App::ColorChanger)] = colorChangerPanel();
	out[static_cast<std::size_t>(App::MarkingMap)] = markingMapPanel();
	return out;
}();

}  // namespace

const AppPanel &appPanel(script::watch::App app) {
	return kPanels[static_cast<std::size_t>(app) % kPanels.size()];
}

}  // namespace poketch_parts

}  // namespace pt::apps
