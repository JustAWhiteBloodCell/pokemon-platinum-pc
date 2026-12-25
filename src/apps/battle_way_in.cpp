#include "apps/battle_way_in.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>

#include "apps/battle_ball.h"
#include "apps/menu_draw.h"
#include "convert/g2d.h"
#include "formats/g2d.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;
using Sheet = WayInPiece::Sheet;

constexpr float kWidth = 256, kHeight = 192, kHalf = 96;
constexpr std::int32_t kRows = 192;
constexpr float kFrames = kPassFrames;
constexpr float kBandSize = 256;  // the band's picture, wide and high

// How far a motion of `length` passes is that ends at `to`: it starts at `from` with `speed`, and speeds up evenly.
struct Motion {
	float from, to, speed, length;
	[[nodiscard]] float at(float pass) const {
		const float t = std::clamp(pass, 0.0f, length);
		if (t == length) {
			return to;  // the sum below can come out a hair to either side, and then a whole dot off
		}
		return from + speed * t + (to - from - speed * length) / (length * length) * t * t;
	}
};

// The whole passes since frame `start`.
float passes(std::uint32_t elapsed, std::uint32_t start) {
	return elapsed <= start ? 0.0f : std::floor(static_cast<float>(elapsed - start) / kFrames);
}

class Pieces {
public:
	// The field's rectangle (left, top) to (right, bottom), moved by `x`.
	void field(float left, float top, float right, float bottom, float x = 0) {
		out_.push_back({Sheet::Field, corners(left + x, top, right + x, bottom),
						corners(left / kWidth, top / kHeight, right / kWidth, bottom / kHeight)});
	}
	void whole() { field(0, 0, kWidth, kHeight); }
	void plain(float left, float top, float right, float bottom, std::array<std::uint8_t, 4> color) {
		out_.push_back({Sheet::Plain, corners(left, top, right, bottom), {}, color});
	}
	void black(float left, float top, float right, float bottom) { plain(left, top, right, bottom, {0, 0, 0, 255}); }
	// A whole sheet with its top left at (left, top).
	void sheet(Sheet sheet, float left, float top, float width, float height, std::array<std::uint8_t, 4> color = {255, 255, 255, 255}) {
		out_.push_back({sheet, corners(left, top, left + width, top + height), corners(0, 0, 1, 1), color});
	}
	// Rows `from` to `to` of a sheet, in parts of its height.
	void part(Sheet sheet, float left, float top, float width, float height, float from, float to, float opacity = 1) {
		out_.push_back({sheet, corners(left, top, left + width, top + height), corners(0, from, 1, to),
						{255, 255, 255, static_cast<std::uint8_t>(opacity * 255)}});
	}
	// Rows `top` to `bottom` of the band from `left` to the screen's right edge, `run` dots on; it goes round at its width.
	void running(float left, float top, float bottom, float run) {
		const float around = kWidth - run;
		const auto part = [&](float from, float to, float shift) {
			if (from < to) {
				out_.push_back({Sheet::Band, corners(from, top, to, bottom),
								corners((from + shift) / kWidth, top / kBandSize, (to + shift) / kWidth, bottom / kBandSize)});
			}
		};
		part(left, std::min(around, kWidth), run);
		part(std::max(left, around), kWidth, run - kWidth);
	}
	// The screen over with `level` of 16 of white or black.
	void cover(std::uint32_t level, bool white) {
		const std::uint8_t c = white ? 255 : 0;
		out_.push_back({Sheet::Plain, corners(0, 0, kWidth, kHeight), {}, {c, c, c, static_cast<std::uint8_t>(level * 255 / 16)}});
	}
	// A ball `size` dots across, its middle at (x, y), turned `turns` of a full turn clockwise. Of `half` 1 the upper half
	// alone, of 2 the lower.
	void ball(Sheet sheet, float x, float y, float size, float turns, float opacity = 1, int half = 0) {
		const float angle = turns * 2 * std::numbers::pi_v<float>, c = std::cos(angle), s = std::sin(angle);
		const float top = half == 2 ? 0.5f : 0.0f, bottom = half == 1 ? 0.5f : 1.0f;
		WayInPiece piece{sheet, {}, corners(0, top, 1, bottom), {255, 255, 255, static_cast<std::uint8_t>(opacity * 255)}};
		for (std::size_t k = 0; k < piece.at.size(); ++k) {
			const float dx = (piece.from[k][0] - 0.5f) * size, dy = (piece.from[k][1] - 0.5f) * size;
			piece.at[k] = {x + dx * c - dy * s, y + dx * s + dy * c};
		}
		out_.push_back(piece);
	}
	// Black fans about the middle, `count` of them from straight right on, each `half` of a turn to either side.
	void fans(std::uint32_t count, float half) {
		constexpr float kReach = 256, kTurn = 2 * std::numbers::pi_v<float>;  // past the corners
		constexpr std::array<float, 2> kMiddle{kWidth / 2, kHalf};
		const auto edge = [&](float turns) {
			return std::array{kMiddle[0] + kReach * std::cos(turns * kTurn), kMiddle[1] + kReach * std::sin(turns * kTurn)};
		};
		for (std::uint32_t k = 0; k < count; ++k) {
			const float middle = static_cast<float>(k) / static_cast<float>(count);
			out_.push_back({Sheet::Plain, {{kMiddle, edge(middle - half), edge(middle), edge(middle + half)}}, {}, {0, 0, 0, 255}});
		}
	}
	// Black outside the circle around (x, y).
	void outside(float x, float y, float radius) {
		for (std::int32_t row = 0; row < kRows; ++row) {
			const float top = static_cast<float>(row), away = std::abs(top + 0.5f - y);
			const float reach = away < radius ? std::sqrt(radius * radius - away * away) : 0;
			black(0, top, x - reach, top + 1);
			black(x + reach, top, kWidth, top + 1);
		}
	}
	std::vector<WayInPiece> take() { return std::move(out_); }

private:
	static std::array<std::array<float, 2>, 4> corners(float left, float top, float right, float bottom) {
		return {{{left, top}, {right, top}, {right, bottom}, {left, bottom}}};
	}
	std::vector<WayInPiece> out_;
};

// Strips of `height` rows go opposite ways: out and back a little, then off the screen (ways 0 and 1).
void strips(Pieces &out, std::uint32_t elapsed, std::int32_t height, float back) {
	constexpr std::uint32_t kSwingFrom = 58, kRushFrom = 70;
	constexpr float kSwing = 7, kSeen = 4, kRush = 6, kSwingSpeed = -12, kRushSpeed = 30, kOff = 255;
	const Motion swing{0, back, kSwingSpeed, kSwing}, rush{back, kOff, kRushSpeed, kRush};
	const float swung = passes(elapsed, kSwingFrom), rushed = passes(elapsed, kRushFrom);
	// The game shows the swing's first passes, then its end.
	const float x = rushed > 0 ? rush.at(rushed) : swing.at(swung > kSeen ? kSwing : swung);
	for (std::int32_t row = 0, n = 0; row < kRows; row += height, ++n) {
		out.field(0, static_cast<float>(row), kWidth, static_cast<float>(std::min(row + height, kRows)), -std::floor(n % 2 == 0 ? x : -x));
	}
}

// Each row off to the side by a sine that runs down 8 rows a pass from frame `start` on. With `woven`, pairs of rows
// go opposite ways.
void wave(Pieces &out, std::uint32_t elapsed, std::uint32_t start, float most, float length, bool woven) {
	constexpr float kRowsAFrame = 4, kFirst = 6;
	if (elapsed < start) {
		out.whole();
		return;
	}
	const float run = std::floor(static_cast<float>(elapsed - start) / kFrames) * kFrames * kRowsAFrame + kFirst;
	for (std::int32_t row = 0; row < kRows; ++row) {
		const float top = static_cast<float>(row);
		const float x = most * std::sin((top + run) / length * 2 * std::numbers::pi_v<float>);
		out.field(0, top, kWidth, top + 1, woven && (row + 1) / 2 % 2 == 0 ? x : -x);
	}
}

void waveAndWipe(Pieces &out, std::uint32_t elapsed, float most, float length) {
	constexpr std::uint32_t kWaveFrom = 36, kWipeFrom = 58;
	constexpr float kBand = 64, kRowsAPass = 8;
	wave(out, elapsed, kWaveFrom, most, length, false);
	const float gone = std::min(passes(elapsed, kWipeFrom) * kRowsAPass, kBand);
	for (float top = 0; gone > 0 && top < kHeight; top += kBand) {
		out.black(0, top, kWidth, top + gone);
	}
}

void circle(Pieces &out, std::uint32_t elapsed) {
	constexpr std::uint32_t kFrom = 56;
	constexpr float kSteps = 12, kWidest = 256;
	out.whole();
	out.outside(kWidth / 2, kHalf, kWidest * (1 - std::min(passes(elapsed, kFrom) / kSteps, 1.0f)));
}

void way0(Pieces &out, std::uint32_t elapsed) { strips(out, elapsed, 5, -2); }
void way1(Pieces &out, std::uint32_t elapsed) { strips(out, elapsed, 2, -3); }
void way2(Pieces &out, std::uint32_t elapsed) { waveAndWipe(out, elapsed, 12, 96); }
void way3(Pieces &out, std::uint32_t elapsed) { waveAndWipe(out, elapsed, 15, 64); }

// A ball grows, turning once; then the picture parts at its middle, half a ball with each half.
void way6(Pieces &out, std::uint32_t elapsed) {
	constexpr std::uint32_t kGrowsFrom = 60, kPartsFrom = 84;
	constexpr float kGrows = 10, kSmallest = 0.01f, kSize = 128;
	constexpr Motion kParts{0, 255, 10, 6};
	const float grown = std::min(passes(elapsed, kGrowsFrom) / kGrows, 1.0f);
	if (elapsed <= kPartsFrom) {
		out.whole();
		if (grown > 0) {
			out.ball(Sheet::LargeBall, kWidth / 2, kHalf, kSize * (kSmallest + (1 - kSmallest) * grown * grown), grown);
		}
		return;
	}
	const float x = std::floor(kParts.at(passes(elapsed, kPartsFrom)));
	out.field(0, 0, kWidth, kHalf, -x);
	out.field(0, kHalf, kWidth, kHeight, x);
	out.ball(Sheet::LargeBall, kWidth / 2 - x, kHalf, kSize, 0, 1, 1);
	out.ball(Sheet::LargeBall, kWidth / 2 + x, kHalf, kSize, 0, 1, 2);
}

// Two balls cross; then each half of the picture closes on its outer corner.
void way7(Pieces &out, std::uint32_t elapsed) {
	constexpr std::uint32_t kCrossFrom = 60, kCloseFrom = 80;
	constexpr float kCrosses = 8, kTurns = 2, kSize = 64, kFar = 320, kUpper = 64, kLower = 128;
	constexpr Motion kAcross{kWidth, 0, -1, 8}, kDown{kHalf, 0, -1, 8};
	const float closed = passes(elapsed, kCloseFrom), width = kAcross.at(closed), height = kDown.at(closed);
	out.field(0, 0, width, height);
	out.field(kWidth - width, kHeight - height, kWidth, kHeight);
	if (const float crossed = passes(elapsed, kCrossFrom) / kCrosses; crossed < 1) {
		const float x = kFar - (kFar + kSize) * crossed;
		out.ball(Sheet::SmallBall, x, kUpper, kSize, kTurns * crossed);
		out.ball(Sheet::SmallBall, kWidth - x, kLower, kSize, -kTurns * crossed);
	}
}

// The waves again; a ball comes up see-through, and black grows from its middle.
void way8(Pieces &out, std::uint32_t elapsed) {
	constexpr std::uint32_t kWaveFrom = 38, kBallFrom = 60, kBlackFrom = 76;
	constexpr float kSteps = 8, kSize = 128;
	wave(out, elapsed, kWaveFrom, 12, 96, true);
	if (const float up = std::min(passes(elapsed, kBallFrom) / kSteps, 1.0f); up > 0) {
		out.ball(Sheet::LargeBall, kWidth / 2, kHalf, kSize, up, up);
	}
	const float grown = std::min(passes(elapsed, kBlackFrom) / kSteps, 1.0f) / 2;
	out.black(kWidth * (0.5f - grown), kHeight * (0.5f - grown), kWidth * (0.5f + grown), kHeight * (0.5f + grown));
}

// The waves; three balls rise, each with a black column behind it.
void way9(Pieces &out, std::uint32_t elapsed) {
	constexpr std::uint32_t kWaveFrom = 42;
	constexpr float kRises = 6, kFrom = 231, kTo = -32, kSize = 64, kColumn = 86;
	struct Riser {
		std::uint32_t from;
		float x, turn;
	};
	constexpr std::array<Riser, 3> kRisers{{{70, 43, 1}, {80, 215, -1}, {86, 129, 1}}};
	wave(out, elapsed, kWaveFrom, 12, 96, true);
	for (const Riser &r : kRisers) {
		const float up = std::min(passes(elapsed, r.from) / kRises, 1.0f), y = kFrom + (kTo - kFrom) * up;
		if (up > 0) {
			out.black(r.x - kColumn / 2, y, r.x + kColumn / 2, kHeight);
			out.ball(Sheet::SmallBall, r.x, y, kSize, r.turn * up);
		}
	}
}

// A ball falls toward the player; then a circle closes from above.
void way10(Pieces &out, std::uint32_t elapsed) {
	constexpr std::uint32_t kFallsFrom = 60, kClosesFrom = 84;
	constexpr float kFalls = 12, kSmallest = 0.1f, kLargest = 2, kSize = 64, kCloses = 8, kWidest = 512, kBelow = 288;
	constexpr Motion kY{-32, 224, 2, kFalls};
	out.whole();
	if (const float fallen = passes(elapsed, kFallsFrom); fallen < kFalls) {
		const float part = fallen / kFalls;
		out.ball(Sheet::SmallBall, kWidth / 2, kY.at(fallen), kSize * (kSmallest + (kLargest - kSmallest) * part), part);
	}
	if (elapsed > kClosesFrom) {
		out.outside(kWidth / 2, kBelow, kWidest * (1 - std::min(passes(elapsed, kClosesFrom) / kCloses, 1.0f)));
	}
}

// Three balls fall; then black squares fill the screen, row by row from the bottom.
void way11(Pieces &out, std::uint32_t elapsed) {
	constexpr float kFalls = 5, kFrom = -32, kTo = 224, kSize = 64, kSquare = 32;
	struct Faller {
		std::uint32_t from;
		float x;
	};
	constexpr std::array<Faller, 3> kFallers{{{58, 128}, {60, 208}, {66, 48}}};
	constexpr std::uint32_t kSquaresFrom = 80;
	constexpr std::array<float, 8> kColumns{0, 2, 5, 7, 1, 6, 3, 4};
	constexpr std::size_t kSquares = 48;
	out.whole();
	for (const Faller &f : kFallers) {
		if (const float down = passes(elapsed, f.from) / kFalls; down > 0 && down < 1) {
			out.ball(Sheet::SmallBall, f.x, kFrom + (kTo - kFrom) * down, kSize, down);
		}
	}
	const std::size_t filled = std::min(static_cast<std::size_t>(passes(elapsed, kSquaresFrom)), kSquares);
	for (std::size_t n = 0; n < filled; ++n) {
		const float left = kColumns[n % kColumns.size()] * kSquare;
		const float bottom = kHeight - static_cast<float>(n / kColumns.size()) * kSquare;
		out.black(left, bottom - kSquare, left + kSquare, bottom);
	}
}

constexpr float kTeamLeft = 64, kTeamTop = 32, kTeamSize = 128, kTeamBlocks = 15;  // the team's sign, as blocks of 1 to 15 dots
constexpr float kPersonSize = 128;                         // a person's picture
constexpr std::uint8_t kUnlit = 255 * 2 / 16;              // the people before the flash
constexpr float kStripeWidth = 192, kStripeHeight = 64;    // a half of the League's band
constexpr std::size_t kLeftShades = 12, kRightShades = 11;  // its pictures, one a pass

// The VS sign about (x, y): from frame `from` its outline shrinks onto it three times, the solid sign there from `solid`.
void sign(Pieces &out, std::uint32_t elapsed, float x, float y, std::uint32_t from, std::uint32_t solid) {
	constexpr float kSize = 64, kShrinks = 6;
	constexpr std::uint32_t kCopies = 3, kEach = 6;  // frames
	if (elapsed >= solid) {
		out.sheet(Sheet::Sign, x - kSize / 2, y - kSize / 2, kSize, kSize);
	}
	for (std::uint32_t copy = kCopies; copy-- > 0;) {
		if (const std::uint32_t start = from + kEach * copy; elapsed >= start) {
			const float size = kSize * std::max(2 - passes(elapsed, start) / kShrinks, 1.0f);
			out.sheet(Sheet::SignLines, x - size / 2, y - size / 2, size, size);
		}
	}
}

// A Gym Leader's: a band with a jagged edge comes in from the right and its lines run to the left; the VS sign's
// outline shrinks onto it three times; the leader slides in, dark, and a flash shows them, with their name.
void leader(Pieces &out, std::uint32_t elapsed) {
	constexpr std::uint32_t kBandFrom = 40, kEdgeFrom = 42, kRunFrom = 40, kSignFrom = 79, kSolidFrom = 97, kLeaderFrom = 111,
							kSlidesFrom = 113, kLitFrom = 151;
	constexpr float kBandTop = 42, kBandBottom = 102, kEdge = 255, kEdgeSteps = 6, kRunAPass = 30;
	constexpr float kTooth = 16, kFirstTip = 49, kDotsARow = 2;
	constexpr float kSignX = 72, kSignY = 74;
	constexpr float kLeaderY = 66;
	constexpr Motion kSlide{272, 214, -64, 4};
	constexpr float kFieldDark = 14.0f / 16;
	out.whole();
	if (elapsed >= kLitFrom) {
		out.plain(0, 0, kWidth, kHeight, {0, 0, 0, static_cast<std::uint8_t>(kFieldDark * 255)});
	}
	if (elapsed < kBandFrom) {
		return;
	}
	const float run = std::fmod(passes(elapsed, kRunFrom) * kRunAPass, kWidth);
	const float edged = passes(elapsed, kEdgeFrom), tip = std::ceil(kEdge * (kEdgeSteps - edged) / kEdgeSteps);
	if (edged < kEdgeSteps) {
		for (float row = kBandTop; row < kBandBottom; ++row) {
			const float in = std::abs(std::remainder(row - kFirstTip, kTooth)) * kDotsARow;
			out.running(std::max(tip - in, 0.0f), row, row + 1, run);
		}
	} else {
		out.running(0, kBandTop, kBandBottom, run);
	}
	if (elapsed >= kLitFrom) {
		out.sheet(Sheet::Name, 0, 0, kWidth, kHeight);
	}
	sign(out, elapsed, kSignX, kSignY, kSignFrom, kSolidFrom);
	if (elapsed >= kLeaderFrom) {
		const float x = std::floor(kSlide.at(passes(elapsed, kSlidesFrom)));
		const std::uint8_t c = elapsed >= kLitFrom ? 255 : kUnlit;
		out.sheet(Sheet::Leader, x - kPersonSize / 2, kLeaderY - kPersonSize / 2, kPersonSize, kPersonSize, {c, c, c, 255});
	}
}

// One of the League's: the player and the foe come in from the sides, each on their half of a band that shimmers; the VS
// sign falls between them; a flash shows them in colour; they shake, and leave by the corners from `leaves` on, the
// shaking stronger from `strong` on. The game's fire about the sign and the lines of light behind the band are not drawn.
void league(Pieces &out, std::uint32_t elapsed, std::uint32_t strong, std::uint32_t leaves) {
	constexpr std::uint32_t kDarkFrom = 29, kComeFrom = 45, kNameFrom = 48, kSignFrom = 51, kSolidFrom = 69, kLitFrom = 125,
							kShimmersFrom = 123, kShakesFrom = 161, kShakeEach = 4, kNameGone = 3;  // before they leave
	constexpr float kPlayerX = 56, kFoeX = 199, kPeopleY = 92, kBandLeftX = 72, kBandRightX = 183, kBandY = 96;
	constexpr float kSignX = 128, kSignY = 96, kFieldDark = 12.0f / 16, kLight = 0.5f, kStrong = 1.5f;
	constexpr Motion kCome{-184, 0, 80, 6}, kLeave{0, -118, -24.3f, 6};
	out.whole();
	if (elapsed >= kDarkFrom) {
		out.plain(0, 0, kWidth, kHeight, {0, 0, 0, static_cast<std::uint8_t>(kFieldDark * 255)});
	}
	const float in = kCome.at(passes(elapsed, kComeFrom));
	float apart = 0;
	if (elapsed >= kShakesFrom) {
		const std::uint32_t still = std::min(elapsed, leaves - 1);  // the last shake before it leaves stays
		const bool back = (still - kShakesFrom) / kShakeEach % 2 != 0;
		apart = (still >= strong ? kStrong : kLight) * (back ? -1.0f : 1.0f) + kLeave.at(passes(elapsed, leaves));
	}
	// The player's half goes up and left, the foe's down and right.
	const auto half = [&](Sheet person, float personX, Sheet band, float bandX, std::size_t shades, float x, float y) {
		const std::size_t shade = elapsed >= kShimmersFrom ? passesIn(elapsed - kShimmersFrom) % shades : 0;
		out.part(band, bandX + x - kStripeWidth / 2, kBandY + y - kStripeHeight / 2, kStripeWidth, kStripeHeight,
				 static_cast<float>(shade) / static_cast<float>(shades), static_cast<float>(shade + 1) / static_cast<float>(shades));
		const std::uint8_t c = elapsed >= kLitFrom ? 255 : kUnlit;
		out.sheet(person, personX + x - kPersonSize / 2, kPeopleY + y - kPersonSize / 2, kPersonSize, kPersonSize, {c, c, c, 255});
	};
	if (elapsed >= kComeFrom) {
		half(Sheet::Player, kPlayerX, Sheet::Band, kBandLeftX, kLeftShades, std::floor(in + apart), std::floor(apart));
		half(Sheet::Leader, kFoeX, Sheet::BandRight, kBandRightX, kRightShades, std::ceil(-in - apart), std::floor(-apart));
	}
	if (elapsed >= kNameFrom && elapsed + kNameGone < leaves) {
		out.sheet(Sheet::Name, 0, 0, kWidth, kHeight);
	}
	sign(out, elapsed, kSignX, kSignY, kSignFrom, kSolidFrom);
}
void elite(Pieces &out, std::uint32_t elapsed) { league(out, elapsed, 205, 225); }
void champion(Pieces &out, std::uint32_t elapsed) { league(out, elapsed, 173, 179); }

// Team Galactic's: six balls fly past, turning and shrinking; then four black fans close on the diagonals.
void galactic(Pieces &out, std::uint32_t elapsed) {
	struct Flight {
		std::uint32_t from;
		Motion x, y;
		float turns;
	};
	constexpr float kFlies = 8, kSize = 64;
	constexpr Motion kGrown{2, 0.01f, -0.4f, kFlies};
	constexpr std::array<Flight, 6> kFlights{{{65, {260, 128, -30, kFlies}, {0, 100, 20, kFlies}, 2},
											  {73, {-16, 128, 30, kFlies}, {160, 100, -20, kFlies}, 1},
											  {83, {0, 128, 30, kFlies}, {-16, 100, 20, kFlies}, -3},
											  {89, {140, 128, -10, kFlies}, {160, 100, -20, kFlies}, -2},
											  {97, {260, 128, -30, kFlies}, {80, 100, 1, kFlies}, -3},
											  {105, {0, 128, 30, kFlies}, {160, 100, -20, kFlies}, 1}}};
	constexpr std::uint32_t kFansFrom = 124;
	constexpr float kSteps = 12, kFull = 1.0f / 8;
	out.whole();
	for (const Flight &flight : kFlights) {
		if (const float pass = passes(elapsed, flight.from); elapsed >= flight.from && pass < kFlies) {
			out.ball(Sheet::SmallBall, flight.x.at(pass), flight.y.at(pass), kSize * kGrown.at(pass), flight.turns * pass / kFlies);
		}
	}
	if (elapsed >= kFansFrom) {
		out.fans(4, kFull * std::min(passes(elapsed, kFansFrom) / kSteps, 1.0f));
	}
}

// Its commanders' and boss's: the team's sign comes up see-through, then goes to blocks as eight black fans fill the screen.
void boss(Pieces &out, std::uint32_t elapsed) {
	constexpr std::uint32_t kUpFrom = 59, kFansFrom = 123;
	constexpr float kUp = 15, kSteps = 16, kLargestBlock = 14, kFull = 1.0f / 16;
	const float fans = std::min(passes(elapsed, kFansFrom) / kSteps, 1.0f), block = std::floor(kLargestBlock * fans);
	out.whole();
	out.part(Sheet::Sign, kTeamLeft, kTeamTop, kTeamSize, kTeamSize, block / kTeamBlocks, (block + 1) / kTeamBlocks,
			 std::min(passes(elapsed, kUpFrom) / kUp, 1.0f));
	if (elapsed >= kFansFrom) {
		out.fans(8, kFull * fans);
	}
}

// Two trainers': a ball comes up see-through and shrinks, a circle closing about it.
void twoTrainers(Pieces &out, std::uint32_t elapsed) {
	constexpr std::uint32_t kUpFrom = 58, kClosesFrom = 84, kShrinksFrom = 87;
	constexpr float kUp = 12, kSteps = 6, kWidest = 256, kSize = 128;
	constexpr Motion kShrinks{1, 0.1f, 0, kSteps};
	out.whole();
	out.outside(kWidth / 2, kHalf, kWidest * (1 - std::min(passes(elapsed, kClosesFrom) / kSteps, 1.0f)));
	out.ball(Sheet::LargeBall, kWidth / 2, kHalf, kSize * kShrinks.at(passes(elapsed, kShrinksFrom)), 0,
			 std::min(passes(elapsed, kUpFrom) / kUp, 1.0f));
}

// Another double battle's: four balls leave the middle, then the four fans.
void doubleBattle(Pieces &out, std::uint32_t elapsed) {
	constexpr std::uint32_t kBallsFrom = 57, kPartFrom = 59, kFansFrom = 68;
	constexpr float kParts = 4, kSize = 64, kSteps = 8, kFull = 1.0f / 8;
	constexpr Motion kAcross{0, 160, 0, kParts}, kDown{0, 128, 0, kParts};
	out.whole();
	if (const float pass = passes(elapsed, kPartFrom); elapsed >= kBallsFrom && pass < kParts) {
		const float x = kAcross.at(pass), y = kDown.at(pass);
		for (const auto &[dx, dy] : {std::array{x, 0.0f}, std::array{-x, 0.0f}, std::array{0.0f, y}, std::array{0.0f, -y}}) {
			out.ball(Sheet::SmallBall, kWidth / 2 + dx, kHalf + dy, kSize, 0);
		}
	}
	if (elapsed >= kFansFrom) {
		out.fans(4, kFull * std::min(passes(elapsed, kFansFrom) / kSteps, 1.0f));
	}
}

void untouched(Pieces &out, std::uint32_t) { out.whole(); }

// The screen's brightness goes to white or black, or back, `steps` even steps of a pass each.
struct Fade {
	std::uint32_t from, steps;
	bool up;
	[[nodiscard]] std::uint32_t end() const { return from + steps * 2; }
	[[nodiscard]] std::uint32_t at(std::uint32_t elapsed) const {
		constexpr std::uint32_t kFull = 16, kOne = 4096;  // the game counts in 4096ths
		const auto step = std::min(static_cast<std::uint32_t>(passes(elapsed, from)), steps);
		const std::uint32_t part = step == steps ? kFull : kFull * kOne / steps * step / kOne;
		const std::uint32_t left = step == steps ? 0 : (kFull * kOne - kFull * kOne / steps * step + kOne - 1) / kOne;
		return up ? part : left;
	}
};

struct Way {
	void (*draw)(Pieces &out, std::uint32_t elapsed);
	bool white;  // the blinks and the end
	std::uint32_t blinksFrom, blinks;
	std::uint32_t end;  // when the screen is all black or white
	std::array<Fade, 3> fades{};  // after the blinks; none has steps 0
};
constexpr std::uint32_t kFirstBlink = 15, kBlinkSteps = 3, kBlinkBack = 10, kBlinkEvery = 20;
constexpr Way kLeaderSteps{leader, true, 17, 1, 245, {{{145, 3, true}, {155, 3, false}, {215, 15, true}}}},
	kLeagueSteps{elite, true, 19, 1, 237, {{{117, 3, true}, {127, 6, false}, {221, 8, true}}}},
	kChampionSteps{champion, true, 19, 1, 191, {{{117, 3, true}, {127, 6, false}, {175, 8, true}}}};
constexpr std::array<Way, kPlaceWays> kPlaceSteps{{{way0, false, kFirstBlink, 2, 86}, {way1, true, kFirstBlink, 2, 86},
												   {way2, false, kFirstBlink, 2, 77}, {way3, true, kFirstBlink, 2, 77},
												   {circle, false, kFirstBlink, 2, 81}, {circle, true, kFirstBlink, 2, 81},
												   {way6, false, kFirstBlink, 2, 100}, {way7, true, kFirstBlink, 2, 100},
												   {way8, false, kFirstBlink, 2, 93}, {way9, true, kFirstBlink, 2, 100},
												   {way10, false, kFirstBlink, 2, 101}, {way11, true, kFirstBlink, 2, 178}}};
constexpr std::array<Way, kWays - kLegendWay> kLastSteps{{{untouched, true, kFirstBlink, 1, 171, {{{151, 10, true}}}},
														  {untouched, true, kFirstBlink, 1, 269, {{{149, 60, true}}}},
														  {galactic, false, kFirstBlink, 2, 151},
														  {boss, true, 16, 2, 157},
														  {twoTrainers, true, kFirstBlink, 2, 97},
														  {doubleBattle, true, kFirstBlink, 2, 87}}};
// From then to the battle's first picture: the field closes and the battle loads.
constexpr std::uint32_t kLoads = 63;

const Way &stepsOf(std::uint8_t way) {
	if (way < kPlaceWays) {
		return kPlaceSteps[way];
	}
	if (way < kLegendWay) {
		return way < kLeagueWay ? kLeaderSteps : way < kChampionWay ? kLeagueSteps : kChampionSteps;
	}
	return kLastSteps[std::min<std::size_t>(way - kLegendWay, kLastSteps.size() - 1)];
}
// The ways by a leader, the League's and a legendary's end white, the others black.
bool endsWhite(std::uint8_t way) { return way >= kLeaderWay && way < kGalacticWay; }

// How much of 16 the screen is white or black.
std::uint32_t coverAt(const Way &way, std::uint32_t elapsed) {
	std::uint32_t level = 0;
	const auto take = [&](const Fade &fade) {
		if (fade.steps != 0 && elapsed >= fade.from) {
			level = fade.at(elapsed);
		}
	};
	for (std::uint32_t blink = 0; blink < way.blinks; ++blink) {
		const std::uint32_t from = way.blinksFrom + blink * kBlinkEvery;
		take({from, kBlinkSteps, true});
		take({from + kBlinkBack, kBlinkSteps, false});
	}
	std::ranges::for_each(way.fades, take);
	return level;
}

}  // namespace

std::uint8_t wayIntoBattle(std::uint8_t ground, bool higher, bool trainer) {
	constexpr std::uint8_t kCave = 5, kWater = 7, kTrainers = 6;
	const std::uint8_t place = ground == kWater ? 2 : ground == kCave ? 4 : 0;
	return static_cast<std::uint8_t>(place + (higher ? 1 : 0) + (trainer ? kTrainers : 0));
}

std::optional<std::uint8_t> ownWay(std::uint8_t trainerClass) {
	struct Own {
		std::uint8_t trainerClass, way;
	};
	constexpr std::array<Own, 19> kOwn{{{0x3E, 12}, {0x4A, 13}, {0x4B, 14}, {0x4C, 15}, {0x4D, 16}, {0x4E, 17}, {0x40, 18}, {0x4F, 19},
										{0x41, 20}, {0x42, 21}, {0x43, 22}, {0x44, 23}, {0x45, kChampionWay}, {0x49, kGalacticWay},
										{0x59, kGalacticWay}, {0x48, kBossWay}, {0x56, kBossWay}, {0x57, kBossWay}, {0x58, kBossWay}}};
	const auto found = std::ranges::find(kOwn, trainerClass, &Own::trainerClass);
	return found != kOwn.end() ? std::optional(found->way) : std::nullopt;
}

std::uint32_t wayInFrames(std::uint8_t way) { return stepsOf(way).end + kLoads; }

std::vector<WayInPiece> wayInPieces(std::uint8_t way, std::uint32_t elapsed) {
	constexpr std::uint32_t kAll = 16;
	const Way &steps = stepsOf(way);
	Pieces out;
	if (elapsed >= steps.end) {
		if (endsWhite(way)) {
			out.cover(kAll, true);
		}
		return out.take();
	}
	steps.draw(out, elapsed);
	if (const std::uint32_t level = coverAt(steps, elapsed); level != 0) {
		out.cover(level, steps.white);
	}
	return out.take();
}

namespace {

// The team's sign at its place on the screen in blocks of 1 to kTeamBlocks dots, counted from the screen's corner, one
// picture under the other.
formats::Image inBlocks(const formats::Image &sign) {
	const auto count = static_cast<std::uint32_t>(kTeamBlocks);
	formats::Image out{sign.width, sign.height * count, {}};
	for (std::uint32_t block = 1; block <= count; ++block) {
		// A block's dots all show its first one; one that starts before the picture shows the picture's first.
		const auto from = [&](std::uint32_t dot, float edge) {
			const auto before = static_cast<std::uint32_t>(edge);
			return std::max((dot + before) / block * block, before) - before;
		};
		for (std::uint32_t y = 0; y < sign.height; ++y) {
			for (std::uint32_t x = 0; x < sign.width; ++x) {
				const std::size_t at = (std::size_t{from(y, kTeamTop)} * sign.width + from(x, kTeamLeft)) * render::kRgbaBytes;
				out.rgba.insert(out.rgba.end(), sign.rgba.begin() + static_cast<std::ptrdiff_t>(at),
								sign.rgba.begin() + static_cast<std::ptrdiff_t>(at + render::kRgbaBytes));
			}
		}
	}
	return out;
}

// The middle kStripeHeight rows of each picture, one under the other.
formats::Image stacked(std::span<const formats::Image> pictures) {
	formats::Image out{pictures.front().width, 0, {}};
	constexpr auto kTall = static_cast<std::uint32_t>(kStripeHeight);
	for (const formats::Image &picture : pictures) {
		const std::size_t row = std::size_t{picture.width} * render::kRgbaBytes, from = (picture.height - kTall) / 2 * row;
		out.rgba.insert(out.rgba.end(), picture.rgba.begin() + static_cast<std::ptrdiff_t>(from),
						picture.rgba.begin() + static_cast<std::ptrdiff_t>(from + kTall * row));
		out.height += kTall;
	}
	return out;
}

}  // namespace

Result<WayInArt> readWayInArt(const fs::Tree &tree, std::uint8_t way, const WayInPeople &people, const formats::Font &font) {
	constexpr std::string_view kArchive = "graphic/field_encounteffect.narc";
	WayInArt art;
	std::optional<Error> failed;
	const auto file = [&](std::size_t member, auto read) -> decltype(read(rom::Bytes{})) {
		auto bytes = tree.member(kArchive, member);
		return bytes ? read(*bytes) : std::unexpected(bytes.error());
	};
	const auto take = [&](Sheet sheet, Result<formats::Image> image) {
		if (image) {
			art[static_cast<std::size_t>(sheet)] = std::move(*image);
		} else if (!failed) {
			failed = Error{std::string(kArchive) + ": " + image.error().message};
		}
	};
	const auto cell = [&](PictureMembers at, std::size_t which, std::uint32_t half) -> Result<formats::Image> {
		auto pictures = readCellPictures(tree, kArchive, at, which + 1, half);
		return pictures ? Result<formats::Image>(std::move(pictures->back())) : std::unexpected(pictures.error());
	};
	const auto signAndName = [&](std::int64_t left, std::int64_t top) {
		constexpr PictureMembers kSign{52, 51, 53};
		take(Sheet::Sign, cell(kSign, 0, 32));
		take(Sheet::SignLines, cell(kSign, 1, 32));
		constexpr std::uint16_t kInk = 0x7FFF, kShadow = 0x2949;
		render::Picture letters{{kScreenWidth, kScreenHeight}, std::vector<std::uint8_t>(std::size_t{kScreenWidth} * kScreenHeight * render::kRgbaBytes)};
		writeLetters(letters, font, people.name, left, top, kInk, kShadow);
		take(Sheet::Name, formats::Image{kScreenWidth, kScreenHeight, std::move(letters.rgba)});
	};
	if (way == kBossWay) {
		auto team = cell({8, 1, 10}, 0, 64);
		take(Sheet::Sign, team ? Result<formats::Image>(inBlocks(*team)) : std::unexpected(team.error()));
	} else if (way < kPlaceWays || way >= kGalacticWay) {
		take(Sheet::SmallBall, cell({2, 0, 4}, 0, 32));
		take(Sheet::LargeBall, cell({5, 0, 7}, 0, 64));
	} else if (way >= kLeaderWay && way < kLeagueWay) {
		// Each leader's files follow the one before's: the band's colours, tiles and screen, and the leader's colours,
		// tiles, cells and animation.
		constexpr std::size_t kBands = 15, kBandFiles = 3, kPeople = 55, kPersonFiles = 4;
		const std::size_t band = kBands + kBandFiles * (way - kLeaderWay), person = kPeople + kPersonFiles * (way - kLeaderWay);
		auto colors = file(band, formats::g2d::readPalettes);
		auto tiles = file(band + 1, formats::g2d::readTiles);
		auto screen = file(band + 2, formats::g2d::readScreen);
		take(Sheet::Band, !colors ? std::unexpected(colors.error()) : !tiles ? std::unexpected(tiles.error())
						  : !screen ? std::unexpected(screen.error()) : convert::screenImage(*screen, *tiles, *colors));
		take(Sheet::Leader, cell({person + 1, person, person + 2}, 0, 64));
		signAndName(121, 80);
	} else if (way >= kLeagueWay && way < kLegendWay) {
		// The band's colours are 39 for the first of the Elite Four, 43 to 46 for the others; its left half's pictures come
		// first, then its right half's.
		constexpr std::array<std::size_t, kLegendWay - kLeagueWay> kBandColors{39, 43, 44, 45, 46};
		constexpr std::size_t kPeople = 87, kPersonFiles = 4;
		const std::size_t person = kPeople + kPersonFiles * (way - kLeagueWay);
		take(Sheet::Leader, cell({person + 1, person, person + 2}, 0, 64));
		// The player's own colours are not the ones shown: those are the front picture's (trainerFront), class 0 or 1.
		constexpr std::string_view kFronts = "poketool/trgra/trfgra.narc";
		constexpr PictureMembers kBoy{148, 1, 149, kFronts}, kGirl{152, 6, 153, kFronts};
		take(Sheet::Player, cell(people.girl ? kGirl : kBoy, 0, 64));
		auto stripes = readCellPictures(tree, kArchive, {40, kBandColors[way - kLeagueWay], 41}, kLeftShades + kRightShades, 96);
		const auto all = stripes ? std::span<const formats::Image>(*stripes) : std::span<const formats::Image>();
		take(Sheet::Band, stripes ? Result<formats::Image>(stacked(all.first(kLeftShades))) : std::unexpected(stripes.error()));
		take(Sheet::BandRight, stripes ? Result<formats::Image>(stacked(all.last(kRightShades))) : std::unexpected(stripes.error()));
		signAndName(167, 104);
	}
	if (failed) {
		return std::unexpected(*failed);
	}
	return art;
}

Result<WayInDrawing> WayInDrawing::create(render::Renderer &renderer, const WayInArt &art, const render::Picture &field) {
	WayInDrawing out;
	for (std::size_t k = 0; k < art.size(); ++k) {
		const bool isField = k == static_cast<std::size_t>(Sheet::Field);
		if (!isField && art[k].rgba.empty()) {
			continue;
		}
		auto made = renderer.makeTexture(isField ? field : render::Picture{{art[k].width, art[k].height}, art[k].rgba}, {render::Filter::Nearest, true});
		if (!made) {
			return std::unexpected(Error{"the way into the battle: " + made.error().message});
		}
		out.sheets_[k] = std::make_shared<const render::Texture>(std::move(*made));
	}
	return out;
}

render::Scene WayInDrawing::scene(std::uint8_t way, std::uint32_t elapsed) {
	constexpr float kFar = 0.9f, kNearer = 1.0f / 65536;
	vertices_.clear(), indices_.clear(), batches_.clear();
	for (const WayInPiece &piece : wayInPieces(way, elapsed)) {
		const auto first = static_cast<std::uint32_t>(vertices_.size());
		const float depth = kFar - static_cast<float>(first) * kNearer;  // each piece over the ones before
		for (std::size_t k = 0; k < piece.at.size(); ++k) {
			vertices_.push_back({{piece.at[k][0] / (kWidth / 2) - 1, piece.at[k][1] / (kHeight / 2) - 1, depth}, piece.color, piece.from[k]});
		}
		if (piece.sheet != Sheet::Plain && !sheets_[static_cast<std::size_t>(piece.sheet)]) {
			continue;
		}
		const render::Texture *sheet = piece.sheet == Sheet::Plain ? nullptr : sheets_[static_cast<std::size_t>(piece.sheet)].get();
		const auto from = static_cast<std::uint32_t>(indices_.size());
		for (const std::uint32_t corner : {0u, 1u, 2u, 0u, 2u, 3u}) {
			indices_.push_back(first + corner);
		}
		const render::Blend blend = piece.sheet == Sheet::Field ? render::Blend::None : render::Blend::Mix;
		if (!batches_.empty() && batches_.back().material.texture == sheet && batches_.back().material.blend == blend) {
			batches_.back().count += 6;
		} else {
			batches_.push_back({from, 6, {sheet, blend}});
		}
	}
	render::Scene scene;
	scene.vertices = vertices_;
	scene.indices = indices_;
	scene.main.batches = batches_;
	return scene;
}

}  // namespace pt::apps
