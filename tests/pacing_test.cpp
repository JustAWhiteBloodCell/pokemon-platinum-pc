#include <cmath>
#include <cstdio>
#include <string>

#include "platform/pacing.h"

using pt::platform::Pacer;

namespace {

int failures = 0;

void check(bool ok, const std::string &what) {
	if (!ok) {
		std::fprintf(stderr, "FAILED: %s\n", what.c_str());
		++failures;
	}
}

constexpr std::uint64_t kSecond = 1'000'000'000;
// A display at 60 Hz, as most are.
constexpr std::uint64_t kDisplay = kSecond / 60;

// Steps given for pictures at 60 Hz from one time to another.
std::uint64_t run(Pacer &pacer, std::uint64_t from, std::uint64_t to) {
	std::uint64_t steps = 0;
	for (std::uint64_t now = from + kDisplay; now < to; now += kDisplay) {
		steps += pacer.due(now);
	}
	return steps + pacer.due(to);
}

void testRate() {
	const double rate = static_cast<double>(Pacer::kClockHz) / static_cast<double>(Pacer::kCyclesPerStep);
	check(std::abs(rate - 59.8261) < 1e-4, "a step is one DS frame, about 59.8261 a second");
	Pacer pacer(1000);
	check(pacer.due(1000) == 0, "nothing at first");
	check(run(pacer, 1000, 1000 + kSecond) == 59, "59 whole steps in the first second");
	check(pacer.due(1000 + 10 * kSecond) == Pacer::kCatchUpFrames, "a stall is capped");
}

// Speed N gives N times the steps in the same time, in steps of the same size, about N for each picture shown.
void testSpeeds() {
	for (int speed = 1; speed <= 10; ++speed) {
		Pacer pacer(0, speed);
		std::uint64_t total = 0;
		bool steady = true;
		for (std::uint64_t frame = 1; frame <= 600; ++frame) {
			const std::uint64_t due = pacer.due(frame * 10 * kSecond / 600);
			steady = steady && (due == static_cast<std::uint64_t>(speed) || due + 1 == static_cast<std::uint64_t>(speed));
			total += due;
		}
		// 10 s at speed N: N times 598.261 steps, rounded down.
		const auto expected = static_cast<std::uint64_t>(10 * speed) * Pacer::kClockHz / Pacer::kCyclesPerStep;
		check(total == expected, "speed " + std::to_string(speed) + ": " + std::to_string(total) + " steps in 10 s");
		check(steady, "speed " + std::to_string(speed) + ": N or N-1 steps for each picture at 60 Hz");
		check(pacer.dropped() == 0, "speed " + std::to_string(speed) + ": nothing dropped while keeping up");
	}
}

void testChanges() {
	Pacer pacer(0);
	check(run(pacer, 0, kSecond) == 59, "one second at 1x");
	pacer.setSpeed(10, kSecond);
	check(pacer.speed() == 10 && pacer.due(kSecond) == 0, "a new speed gives nothing for no time");
	check(pacer.due(kSecond + kDisplay) == 9, "then about ten for a picture");
	pacer.setSpeed(0, 2 * kSecond);
	check(pacer.speed() == 1, "no slower than 1x");
	pacer.setSpeed(11, 2 * kSecond);
	check(pacer.speed() == 10, "no faster than 10x");
	pacer.setSpeed(3, 2 * kSecond);
	check(pacer.due(2 * kSecond - kDisplay) == 0, "a clock that goes back gives nothing");
}

void testStall() {
	Pacer pacer(0, 2);
	check(pacer.due(kDisplay) == 1, "about two steps a picture at 2x, 1.99 here");
	check(pacer.due(5 * kSecond) == Pacer::kCatchUpFrames * 2, "after a stall, a few pictures' worth only");
	const std::uint64_t all = 10 * Pacer::kClockHz / Pacer::kCyclesPerStep;  // 5 s at 2x
	check(pacer.dropped() == all - 1 - Pacer::kCatchUpFrames * 2, "the rest dropped: " + std::to_string(pacer.dropped()));
	check(pacer.due(5 * kSecond + kDisplay) <= 2, "and then on as before, not catching up");
	check(pacer.due(5 * kSecond + kDisplay) == 0, "the same time again gives nothing");
}

}  // namespace

int main() {
	testRate();
	testSpeeds();
	testChanges();
	testStall();
	return failures == 0 ? 0 : 1;
}
