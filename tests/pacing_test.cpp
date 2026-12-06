#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <vector>

#include "apps/pattern.h"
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

// The fixed step of the stand-in simulation: a function of state and input, with the state saved and loaded whole.
void testStep() {
	using pt::apps::PatternInput, pt::apps::PatternState;
	const auto inputs = [](std::uint64_t i) {
		return PatternInput{static_cast<std::int32_t>(i % 3) - 1, i % 7 == 0 ? 1 : 0};
	};
	PatternState a, b;
	for (std::uint64_t i = 0; i < 1000; ++i) {
		a = pt::apps::step(a, inputs(i));
		b = pt::apps::step(b, inputs(i));
	}
	check(a == b && a.steps == 1000, "same state and inputs, same state");
	PatternState far;
	for (int i = 0; i < 200; ++i) {
		far = pt::apps::step(far, {1, -1});
	}
	check(far.x == pt::apps::kReach && far.y == -pt::apps::kReach, "the triangle stays within reach");
	check(pt::apps::step({}, {5, -9}) == PatternState{1, 1, -1}, "input is a direction, not a distance");

	// Saved midway and loaded, the run goes on as if never stopped.
	PatternState run;
	std::vector<std::uint8_t> midway;
	for (std::uint64_t i = 0; i < 1000; ++i) {
		if (i == 500) {
			midway = pt::apps::save(run);
		}
		run = pt::apps::step(run, inputs(i));
	}
	auto loaded = pt::apps::load(midway);
	check(loaded.has_value() && loaded->steps == 500, "a saved state loads");
	if (loaded) {
		for (std::uint64_t i = 500; i < 1000; ++i) {
			*loaded = pt::apps::step(*loaded, inputs(i));
		}
		check(*loaded == run, "and runs on to the same state");
	}

	const std::vector<std::uint8_t> good = pt::apps::save({0x0123456789abcdefull, -3, 64});
	check(pt::apps::load(good) == PatternState{0x0123456789abcdefull, -3, 64}, "every field round trips");
	for (std::size_t size = 0; size < good.size(); ++size) {
		check(!pt::apps::load(std::span(good).first(size)), "truncated to " + std::to_string(size) + " bytes: refused");
	}
	auto longer = good;
	longer.push_back(0);
	check(!pt::apps::load(longer), "with a byte more: refused");
	for (std::size_t at = 0; at < good.size(); ++at) {
		auto damaged = good;
		damaged[at] ^= 0x10;
		check(!pt::apps::load(damaged), "a bit flipped at byte " + std::to_string(at) + ": refused");
	}
	// Checksummed as it should be, but with the triangle beyond reach: refused all the same.
	const std::vector<std::uint8_t> beyond = pt::apps::save({1, 65, 0});
	check(!pt::apps::load(beyond), "a state out of reach: refused");
}

}  // namespace

int main() {
	testStep();
	testRate();
	testSpeeds();
	testChanges();
	testStall();
	return failures == 0 ? 0 : 1;
}
