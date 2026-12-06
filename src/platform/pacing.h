#pragma once

#include <cstdint>

namespace pt::platform {

// When simulation steps are due, from the host's clock. The step is always one DS frame; speed only changes how many
// run in a given time, and so for each picture shown (docs/design/pc.md R1). Host-side only: the simulation never
// sees the time.
class Pacer {
public:
	// The DS's clock, and its cycles from one picture to the next: about 59.8261 steps a second. From public hardware
	// documentation, not yet measured by the harness (docs/open-items.md).
	static constexpr std::uint64_t kClockHz = 33'513'982, kCyclesPerStep = 560'190;
	static constexpr int kMinSpeed = 1, kMaxSpeed = 10;
	// After a stall (a breakpoint, a dragged window) no more than this many pictures' worth of steps run at once; the
	// rest are dropped, so that a slow machine falls behind rather than spiralling.
	static constexpr std::uint64_t kCatchUpFrames = 4;

	// now: nanoseconds of the host's clock, never going back.
	explicit Pacer(std::uint64_t now, int speed = 1);

	int speed() const { return speed_; }
	// Clamped to 1 to 10. Steps already run stay run; the new speed counts from now.
	void setSpeed(int speed, std::uint64_t now);
	// How many steps to run now so that the steps keep up with the time at the speed.
	[[nodiscard]] std::uint64_t due(std::uint64_t now);
	// Steps that were due but not given out, after stalls, since the pacer was made.
	std::uint64_t dropped() const { return dropped_; }

private:
	// Steps that have come due at the speed from origin_ to now.
	std::uint64_t reached(std::uint64_t now) const;

	std::uint64_t origin_;
	int speed_;
	std::uint64_t settled_ = 0;  // steps given out or dropped since origin_
	std::uint64_t dropped_ = 0;
};

}  // namespace pt::platform
