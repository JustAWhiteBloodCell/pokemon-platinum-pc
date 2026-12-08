#include "apps/trade_screen_ball.h"

#include <algorithm>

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
	if (frame >= kLandFirst && frame < kLandEnd) {
		return landed((frame - kLandFirst) / kStepFrames);
	}
	return std::nullopt;
}

std::optional<TradeBall> tradeBallShown(std::uint32_t frame) {
	return frame < kBallShownLate ? std::nullopt : tradeBall(frame - kBallShownLate);
}

}  // namespace pt::apps
