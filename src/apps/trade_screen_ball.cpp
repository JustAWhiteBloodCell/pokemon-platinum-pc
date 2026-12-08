#include "apps/trade_screen_ball.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace pt::apps {

namespace {

constexpr std::uint32_t kStepFrames = 2;
constexpr std::int32_t kGravity = 0x780;  // taken off the speed each step

// Phase 0 (trade.md, The ball): shown from the first step at 388 to 536. It starts at (0, 26.5, 115.5) turned 0xF000
// about y, rising at 0x2F60. Below the floor it is set on it and its speed turns back at 44/100 (toward zero); the
// first bounce starts the roll at 0xB0 a step, and the third (or a speed under 0xFA0) adds 0x50 and settles it. The
// roll moves x and z by 5 x the rate and turns it about x by the rate and about z the other way; once settled the
// rate drops by 14 a step for 30 steps (the harness: the last move at 532).
constexpr std::uint32_t kDropFirst = 388, kDropEnd = 536;
constexpr std::int32_t kDropY = 0x1A800, kDropZ = 0x73800, kDropSpeed = 0x2F60, kFloor = -0x4000;
constexpr std::int32_t kBounceKept = 44, kBounceOf = 100, kSettleSpeed = 0xFA0, kBounces = 3;
constexpr std::int32_t kRollRate = 0xB0, kRollAdded = 0x50, kRollMove = 5, kRollSlowing = 14, kRollSteps = 30;
constexpr std::uint16_t kStartTurn = 0xF000;

// Phase 6: shown from 2144 to 2248 at (0, 19, 120), its alpha (k + 1) x 0x18CC >> 12 on step k until opaque. It turns
// about y by 0x1000 a step, and from 2188 by 123 less each step. From 2210 it falls from rest; below -0xB000 its speed
// turns back whole and it rises at that speed to 19.0.
constexpr std::uint32_t kLandFirst = 2144, kLandEnd = 2248, kEasingFirst = 2188, kFallFirst = 2210;
constexpr std::int32_t kLandY = 0x13000, kLandZ = 0x78000, kLandBottom = -0xB000;
constexpr std::int32_t kAlphaStep = 0x18CC, kAlphaShift = 12;
constexpr std::int32_t kSpin = 0x1000, kSpinEasing = 123;

std::uint16_t turned(std::uint16_t angle, std::int32_t by) { return static_cast<std::uint16_t>(angle + by); }

// Phase 1 (trade.md, The ball in phase 1): steps from kPathBallFirst; shown with the camera turned kPathTilt about x
// until kPathBallGone, then from kPathBallBack, after the swap, level, until the phase ends. The first part rises
// kRiseSteps steps from y -55.5 to -8.0 while it circles (x and z by the radii's cosine and sine of the orbit's turn,
// the radii and the orbit's speed eased to their ends), its alpha up over kFadeSteps steps; then it climbs, gaining
// kClimbGain a step, the radii eased to 4.0 and its turn about x to kSpinX. After the swap it starts again lower at
// twice the size: it rises kComeSteps steps, holds kHoldSteps, sinks to kSinkTo in kSinkSteps, waits kWaitSteps and
// leaves upward at kLeaveSpeed, kBackSteps steps after the swap in all.
constexpr std::uint32_t kPathBallFirst = 598, kPathBallGone = 752, kPathBallBack = 758, kPathBallEnd = 1156;
// The first part's steps: its last step, on kPathBallGone, hides the ball.
constexpr std::uint32_t kGoneSteps = (kPathBallGone - kPathBallFirst) / kStepFrames + 1, kBackSteps = 193;
constexpr std::uint16_t kPathTilt = 0xEBE0;
constexpr std::int32_t kPathStartY = -0x37800, kRiseTo = -0x8000, kRiseSteps = 30, kPathScale = 0x1C00;
constexpr std::int32_t kRadiusX = 0x29000, kRadiusZ = 0x14000, kOrbitFrom = 0x4000, kOrbitTo = 0xD00;
constexpr std::int32_t kFadeSteps = 24;
constexpr std::int32_t kClimbGain = 0x200, kNarrowTo = 0x4000, kNarrowSteps = 60, kSpinX = -0x800, kSpinXSteps = 30;
constexpr std::int32_t kComeSpeed = 0x58CC, kComeBelow = 0x80000, kComeSteps = 20, kBackScale = 0x2000;
constexpr std::int32_t kSpinZ = 0x100, kSpinZSteps = 50, kStopYSteps = 30;
constexpr std::int32_t kHoldSteps = 110, kSinkTo = -0x3A800, kSinkSteps = 53, kWaitSteps = 1, kLeaveSpeed = 0x20000;
// The orbit's turn in degrees is turn / kDegree; sine and cosine are the hardware table's, 4096 steps to a turn.
constexpr std::int32_t kDegree = 0xB6, kDegrees = 360, kTurnUnits = 65536, kTableShift = 4, kTableSteps = 4096;

// A value eased to `target` in `steps` equal steps (the step rounded toward zero), the last setting the target. A
// primed one takes its first step when it starts.
struct Ease {
	std::int32_t value = 0, target = 0, by = 0, left = 0;
	void start(std::int32_t to, std::int32_t steps, bool primed) {
		target = to;
		by = (to - value) / steps;
		left = steps;
		value += primed ? by : 0;
	}
	void step() {
		if (left > 0) {
			value = --left == 0 ? target : value + by;
		}
	}
};

enum class Leg : std::uint8_t { Rise, Climb, Come, Hold, Sink, Wait, Leave };
constexpr std::size_t kLegs = 7;

struct Path {
	TradeBall ball;
	Leg leg = Leg::Rise;
	std::int32_t speed = 0, gain = 0, count = 0;
	Ease radiusX, radiusZ, orbit;
	std::array<Ease, 3> spin;
	std::uint16_t turn = 0;
};

// The hardware's sine of `degrees`, in 4096ths.
std::int32_t tableSin(std::int32_t degrees) {
	const std::int32_t index = ((degrees * kTurnUnits + kDegrees / 2) / kDegrees) >> kTableShift;
	return static_cast<std::int32_t>(std::lround(std::sin(2 * std::numbers::pi * index / kTableSteps) * kFx32One));
}
std::int32_t tableCos(std::int32_t degrees) { return tableSin((degrees + kDegrees / 4) % kDegrees); }
constexpr unsigned kFx32Bits = 12;
std::int32_t times(std::int32_t a, std::int32_t b) {
	return static_cast<std::int32_t>((std::int64_t{a} * b + kFx32One / 2) >> kFx32Bits);
}

// Each leg's move of a step, and what it starts when it ends.
using LegMove = void (*)(Path &);
constexpr std::array<LegMove, kLegs> kLegMoves{
	[](Path &p) {  // Rise
		p.ball.at[1] += p.speed;
		if (++p.count == kRiseSteps) {
			p.leg = Leg::Climb;
			p.speed = 0;
			p.gain = kClimbGain;
			p.radiusX.start(kNarrowTo, kNarrowSteps, true);
			p.radiusZ.start(kNarrowTo, kNarrowSteps, true);
			p.spin[0].start(kSpinX, kSpinXSteps, false);
		}
	},
	[](Path &p) {  // Climb
		p.speed += p.gain;
		p.ball.at[1] += p.speed;
	},
	[](Path &p) {  // Come
		p.ball.at[1] += p.speed;
		p.leg = --p.count == 0 ? Leg::Hold : p.leg;
	},
	[](Path &p) {  // Hold
		if (++p.count > kHoldSteps) {
			p.speed = (kSinkTo - p.ball.at[1]) / kSinkSteps;
			p.count = kSinkSteps;
			p.leg = Leg::Sink;
		}
	},
	[](Path &p) {  // Sink
		p.ball.at[1] += p.speed;
		p.leg = --p.count == 0 ? Leg::Wait : p.leg;
	},
	[](Path &p) {  // Wait
		if (++p.count > kWaitSteps) {
			p.speed = kLeaveSpeed;
			p.leg = Leg::Leave;
		}
	},
	[](Path &p) { p.ball.at[1] += p.speed; },  // Leave
};

// A step: the leg's move, then the orbit, the radii, the place and the turns.
void pathStep(Path &p) {
	kLegMoves[static_cast<std::size_t>(p.leg)](p);
	p.orbit.step();
	p.turn = static_cast<std::uint16_t>(p.turn + p.orbit.value);
	p.radiusX.step();
	p.radiusZ.step();
	const std::int32_t degrees = (p.turn / kDegree) % kDegrees;
	p.ball.at[0] = times(p.radiusX.value, tableCos(degrees));
	p.ball.at[2] = times(p.radiusZ.value, tableSin(degrees));
	for (Ease &e : p.spin) {
		e.step();
	}
	p.ball.angles[0] = turned(p.ball.angles[0], p.spin[0].value);
	p.ball.angles[1] = turned(p.ball.angles[1], p.orbit.value + p.spin[1].value);
	p.ball.angles[2] = turned(p.ball.angles[2], p.spin[2].value);
}

// The start after the swap: lower, twice the size, the camera level, the circling and the turn about y eased away.
void comeBack(Path &p) {
	p.leg = Leg::Come;
	p.speed = kComeSpeed;
	p.ball.at[1] = kComeSpeed - kComeBelow;
	p.count = kComeSteps;
	p.ball.scale = kBackScale;
	p.ball.tilt = 0;
	p.radiusX.start(0, kComeSteps, true);
	p.radiusZ.start(0, kComeSteps, true);
	p.spin[1].start(-p.orbit.value, kStopYSteps, false);
	p.spin[2].start(kSpinZ, kSpinZSteps, false);
}

TradeBall travelled(std::uint32_t steps) {
	Path p;
	p.ball = {{0, kPathStartY, 0}, {0, 0, 0}, 0, kPathScale, kPathTilt};
	p.speed = (kRiseTo - kPathStartY) / kRiseSteps;
	p.radiusX.start(kRadiusX, kRiseSteps, true);
	p.radiusZ.start(kRadiusZ, kRiseSteps, true);
	p.orbit.value = kOrbitFrom;
	p.orbit.start(kOrbitTo, kRiseSteps, true);
	for (std::uint32_t n = 1; n <= std::min(steps, kGoneSteps + kBackSteps); ++n) {
		if (n == kGoneSteps + 1) {
			comeBack(p);
		}
		pathStep(p);
		p.ball.alpha = static_cast<std::uint8_t>(std::min(static_cast<std::int32_t>(n), kFadeSteps) * kBallOpaque / kFadeSteps);
	}
	return p.ball;
}

TradeBall dropped(std::uint32_t steps) {
	TradeBall ball{{0, kDropY, kDropZ}, {0, kStartTurn, 0}, kBallOpaque};
	std::int32_t speed = kDropSpeed, rate = 0, bounces = 0, settled = 0;
	for (std::uint32_t n = 0; n < steps; ++n) {
		if (bounces < kBounces) {
			ball.at[1] += speed;
			speed -= kGravity;
			if (ball.at[1] <= kFloor) {
				ball.at[1] = kFloor;
				speed = -(speed * kBounceKept / kBounceOf);
				rate = ++bounces == 1 ? kRollRate : rate;
				bounces = speed < kSettleSpeed ? kBounces : bounces;
				rate += bounces == kBounces ? kRollAdded : 0;
			}
		} else if (settled < kRollSteps) {
			rate -= kRollSlowing;
			++settled;
		} else {
			break;
		}
		ball.at[0] += rate * kRollMove;
		ball.at[2] += rate * kRollMove;
		ball.angles[0] = turned(ball.angles[0], rate);
		ball.angles[2] = turned(ball.angles[2], -rate);
	}
	return ball;
}

TradeBall landed(std::uint32_t steps) {
	TradeBall ball{{0, kLandY, kLandZ}, {0, kStartTurn, 0}, 0};
	std::int32_t spin = kSpin, speed = 0;
	std::optional<std::int32_t> rise;
	for (std::uint32_t n = 0; n <= steps; ++n) {
		const std::uint32_t frame = kLandFirst + n * kStepFrames;
		ball.alpha = static_cast<std::uint8_t>(
			std::min<std::int32_t>(kBallOpaque, static_cast<std::int32_t>(n + 1) * kAlphaStep >> kAlphaShift));
		if (frame >= kEasingFirst) {
			spin -= kSpinEasing;
		}
		ball.angles[1] = turned(ball.angles[1], spin);
		if (frame < kFallFirst) {
			continue;
		}
		if (!rise) {
			ball.at[1] += speed;
			speed -= kGravity;
			if (ball.at[1] < kLandBottom) {
				rise = -speed;
			}
		} else {
			ball.at[1] = std::min(kLandY, ball.at[1] + *rise);
		}
	}
	return ball;
}

}  // namespace

std::optional<TradeBall> tradeBall(std::uint32_t frame) {
	if (frame >= kDropFirst && frame < kDropEnd) {
		return dropped((frame - kDropFirst) / kStepFrames + 1);
	}
	if (frame >= kPathBallFirst && frame < kPathBallGone) {
		return travelled((frame - kPathBallFirst) / kStepFrames + 1);
	}
	if (frame >= kPathBallBack && frame < kPathBallEnd) {
		return travelled(kGoneSteps + (frame - kPathBallBack) / kStepFrames + 1);
	}
	if (frame >= kLandFirst && frame < kLandEnd) {
		return landed((frame - kLandFirst) / kStepFrames);
	}
	return std::nullopt;
}

std::optional<TradeBall> tradeBallShown(std::uint32_t frame) {
	return frame < kBallShownLate ? std::nullopt : tradeBall(frame - kBallShownLate);
}

}  // namespace pt::apps
