#include "platform/pacing.h"

#include <algorithm>

namespace pt::platform {

namespace {

// Hours of nanoseconds times ten times the clock do not fit in 64 bits.
__extension__ using Wide = unsigned __int128;

}  // namespace

Pacer::Pacer(std::uint64_t now, int speed) : origin_(now), speed_(std::clamp(speed, kMinSpeed, kMaxSpeed)) {}

void Pacer::setSpeed(int speed, std::uint64_t now) {
	origin_ = now;
	speed_ = std::clamp(speed, kMinSpeed, kMaxSpeed);
	settled_ = 0;
}

std::uint64_t Pacer::reached(std::uint64_t now) const {
	if (now <= origin_) {
		return 0;
	}
	const Wide elapsed = now - origin_;
	return static_cast<std::uint64_t>(elapsed * static_cast<unsigned>(speed_) * kClockHz /
									  (Wide{kCyclesPerStep} * 1'000'000'000u));
}

std::uint64_t Pacer::due(std::uint64_t now) {
	const std::uint64_t target = reached(now);
	if (target <= settled_) {
		return 0;  // a clock that went back, or no time
	}
	const std::uint64_t most = kCatchUpFrames * static_cast<unsigned>(speed_);
	if (target - settled_ > most) {
		dropped_ += target - settled_ - most;
		settled_ = target - most;
	}
	const std::uint64_t steps = target - settled_;
	settled_ = target;
	return steps;
}

}  // namespace pt::platform
