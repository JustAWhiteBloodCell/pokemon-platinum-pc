#include "apps/trade_screen_ball.h"

#include <algorithm>

// The ball's flights in phases 2 and 4 and its drop in phase 5 (docs/re/trade.md, The flights).
namespace pt::apps {

namespace {

constexpr std::uint32_t kStepFrames = 2;

// A flight steps twice on its first frame, then every kStepFrames frames, but for the step the screens' swap takes
// (`lost`). The number of steps run by `frame`.
std::int32_t flightSteps(std::uint32_t frame, std::uint32_t first, std::uint32_t lost) {
	if (frame < first) {
		return 0;
	}
	const std::uint32_t before = (std::min(frame, lost - kStepFrames) - first) / kStepFrames + 2;
	const std::uint32_t after = frame >= lost + kStepFrames ? (frame - lost - kStepFrames) / kStepFrames + 1 : 0;
	return static_cast<std::int32_t>(before + after);
}

// A value moved from `from` to `to` in kRampSteps steps of (to - from) / kRampSteps (rounded toward zero), `steps`
// taken.
constexpr std::int32_t kRampSteps = 12;
std::int32_t ramp(std::int32_t from, std::int32_t to, std::int32_t steps) {
	return steps <= 0 ? from : steps >= kRampSteps ? to : from + steps * ((to - from) / kRampSteps);
}

// Both flights circle their base: x by radius x times the cosine, y by radius z times the sine of the orbit's turn,
// which starts at kOrbitStart and moves kOrbitStep a step, taken after the place. The ball turns kSpinStep about x a
// step, before the place, from kStartAngles; the camera's half field of view is kFlightFov.
constexpr std::int32_t kOrbitStart = 0xD870, kOrbitStep = 2736, kSpinStep = 0x300;
constexpr std::array<std::uint16_t, 3> kStartAngles{0x2000, 0xE000, 0};
constexpr std::int32_t kWideX = 0x12800, kWideZ = 0x18C00, kNarrow = 0x800, kFull = 0x1000, kSmall = 0x200;
constexpr std::uint16_t kFlightFov = 0x7D2;
// The camera's tilt about x, and the turn in place it has from phase 2's swap to phase 4's: the swap turns the camera,
// it does not move it (trade.md, The flights).
constexpr std::uint16_t kFlightTilt = 0x18E3, kSwapTurn = 0x1150;

struct Flight {
	std::int32_t steps = 0, moves = 0;      // steps taken, and of them the base's moves
	std::int32_t radiusX = 0, radiusZ = 0, scale = 0;
	std::int32_t direction = 1;  // the orbit's sign; the spin's is the other
	std::array<std::int32_t, 3> base{}, move{};
};

TradeBall circled(const Flight &f, std::uint16_t turn) {
	const std::int32_t orbit = (kOrbitStart + f.direction * kOrbitStep * (f.steps - 1)) & 0xFFFF;
	const std::int32_t degrees = orbit / kDegree % kDegrees;
	TradeBall ball;
	ball.at = {f.base[0] + times(f.radiusX, tableCos(degrees)),
			   f.base[1] + f.moves * f.move[1] + times(f.radiusZ, tableSin(degrees)), f.base[2] + f.moves * f.move[2]};
	ball.angles = kStartAngles;
	ball.angles[0] = static_cast<std::uint16_t>(ball.angles[0] - f.direction * kSpinStep * f.steps);
	ball.scale = f.scale;
	ball.alpha = kBallOpaque;
	ball.tilt = kFlightTilt;
	ball.turn = turn;
	ball.fov = kFlightFov;
	return ball;
}

// Phase 2 (trade.md, The flights): steps from kLeavesFirst; the base moves kLeavesMoves steps, then the radii and the
// scale shrink over kRampSteps steps; the ball is hidden on step kLeavesSteps. The screens swap on kLeavesSwap.
constexpr std::uint32_t kLeavesFirst = 1184, kLeavesLost = 1198, kLeavesSwap = 1200;
constexpr std::int32_t kLeavesMoves = 59, kLeavesSteps = 72;
constexpr std::array<std::int32_t, 3> kLeavesBase{0, -0xAF200, 0xE2000}, kLeavesMove{0, 0x134C4, -0xB2AA};

std::optional<TradeBall> leaving(std::uint32_t frame) {
	Flight f;
	f.steps = flightSteps(frame, kLeavesFirst, kLeavesLost);
	if (f.steps == 0 || f.steps >= kLeavesSteps) {
		return std::nullopt;
	}
	const std::int32_t shrunk = f.steps - (kLeavesMoves + 1);
	f.moves = std::min(f.steps - 1, kLeavesMoves);
	f.radiusX = ramp(kWideX, kNarrow, shrunk);
	f.radiusZ = ramp(kWideZ, kNarrow, shrunk);
	f.scale = ramp(kFull, kSmall, shrunk);
	f.direction = -1;
	f.base = kLeavesBase;
	f.move = kLeavesMove;
	return circled(f, frame < kLeavesSwap ? 0 : kSwapTurn);
}

// Phase 4: steps from kArrivesFirst; the radii and the scale grow over kRampSteps steps, the base moves from step
// kArrivesStill + 1; the ball is hidden on step kArrivesSteps. The screens swap on kArrivesSwap.
constexpr std::uint32_t kArrivesFirst = 1571, kArrivesLost = 1705, kArrivesSwap = 1707;
constexpr std::int32_t kArrivesStill = 7, kArrivesSteps = 76;
constexpr std::array<std::int32_t, 3> kArrivesBase{0, 0x3D6C00, -0x1BC000}, kArrivesMove{0, -0x10D3A, 0x936D};

std::optional<TradeBall> arriving(std::uint32_t frame) {
	Flight f;
	f.steps = flightSteps(frame, kArrivesFirst, kArrivesLost);
	if (f.steps == 0 || f.steps >= kArrivesSteps) {
		return std::nullopt;
	}
	f.moves = std::max(0, f.steps - kArrivesStill);
	f.radiusX = ramp(kNarrow, kWideX, f.steps);
	f.radiusZ = ramp(kNarrow, kWideZ, f.steps);
	f.scale = ramp(kSmall, kFull, f.steps);
	f.base = kArrivesBase;
	f.move = kArrivesMove;
	return circled(f, frame < kArrivesSwap ? kSwapTurn : 0);
}

// Phase 5: shown from kDropShown to kDropGone at twice the size, turned about y kDropSpin a step from kDropShown. It
// drops from y 140.0 by (50.0 - 140.0) / kDropSteps on each of kDropSteps steps from kDropFirst, then its alpha falls
// from opaque by kFadeStep (4096ths) a step from kFadeFirst, kFadeSteps steps, the last setting 0.
constexpr std::uint32_t kDropShown = 1780, kDropFirst = 1800, kFadeFirst = 1924, kDropGone = 2102;
constexpr std::int32_t kDropFrom = 140 * kFx32One, kDropTo = 50 * kFx32One, kDropSteps = 16, kDropScale = 0x2000;
constexpr std::int32_t kDropSpin = 0x1000, kFadeSteps = 40, kFadeStep = -(kBallOpaque * kFx32One) / kFadeSteps;
constexpr unsigned kFx32Shift = 12;

std::optional<TradeBall> dropping(std::uint32_t frame) {
	if (frame < kDropShown || frame >= kDropGone) {
		return std::nullopt;
	}
	const auto stepsFrom = [&](std::uint32_t first) {
		return frame < first ? 0 : static_cast<std::int32_t>((frame - first) / kStepFrames + 1);
	};
	TradeBall ball;
	ball.scale = kDropScale;
	ball.at[1] = kDropFrom + std::min(stepsFrom(kDropFirst), kDropSteps) * ((kDropTo - kDropFrom) / kDropSteps);
	ball.angles[1] = static_cast<std::uint16_t>(kDropSpin * ((frame - kDropShown) / kStepFrames));
	const std::int32_t faded = stepsFrom(kFadeFirst);
	ball.alpha = static_cast<std::uint8_t>(
		faded >= kFadeSteps ? 0 : (kBallOpaque * kFx32One + faded * kFadeStep) >> kFx32Shift);
	return ball;
}

}  // namespace

std::optional<TradeBall> flightBall(std::uint32_t frame) {
	if (auto ball = leaving(frame)) {
		return ball;
	}
	if (auto ball = arriving(frame)) {
		return ball;
	}
	return dropping(frame);
}

}  // namespace pt::apps
