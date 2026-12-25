#pragma once

// The time machine's moments and input record (docs/design/time-machine.md): bytes in and out, no window, no clock.

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "input/controls.h"
#include "rom/rom.h"

namespace pt::apps {

// Time is counted in steps of play, 60 of them taken as a second.
inline constexpr std::uint64_t kPlayStepsPerSecond = 60;

inline constexpr std::uint16_t kDrainMs = 250;  // the fast HP drain's time by default

// What one step was given from outside its state.
struct StepInput {
	input::Actions held{}, pressed{};
	input::Pointer pointer{};
	bool confirm = false;    // a Confirm kept from a picture without a step
	bool stoodStill = false;  // the field had no step before this one (the Pokétch's panel then waits)
	std::uint8_t speed = 1;  // which times the battle's fast HP drain
	std::uint16_t drainMs = kDrainMs;  // how long the fast HP drain takes; 0: the game's rate
	std::string typed{};       // the letters typed into a naming screen

	bool operator==(const StepInput &) const = default;
};

// What every step was given, from step `first()` up to `end()`. Equal steps in a row are one entry with a count.
class InputRecord {
public:
	void push(const StepInput &in);
	[[nodiscard]] std::uint64_t first() const { return first_; }
	[[nodiscard]] std::uint64_t end() const { return end_; }
	// Step `n`'s, or none outside the record.
	[[nodiscard]] std::optional<StepInput> at(std::uint64_t n) const;
	void dropBefore(std::uint64_t step);
	void cutTo(std::uint64_t step);  // steps from `step` on are dropped
	void startAt(std::uint64_t step);  // empty, its first step to come `step`
	[[nodiscard]] InputRecord between(std::uint64_t from, std::uint64_t to) const;
	[[nodiscard]] std::size_t entries() const { return runs_.size(); }

	[[nodiscard]] std::vector<std::uint8_t> save() const;
	[[nodiscard]] static rom::Result<InputRecord> load(std::span<const std::uint8_t> bytes);

	bool operator==(const InputRecord &) const = default;

private:
	struct Run {
		std::uint64_t from = 0;  // its first step
		StepInput in;

		bool operator==(const Run &) const = default;
	};
	[[nodiscard]] std::size_t runAt(std::uint64_t step) const;

	std::deque<Run> runs_;
	std::uint64_t first_ = 0, end_ = 0;
};

// Where a moment was, for the screen.
struct MomentPlace {
	std::uint16_t zone = 0;
	bool battle = false;
	std::uint32_t saves = 0;  // how often the game had been saved to the disk since play began

	bool operator==(const MomentPlace &) const = default;
};

struct Moment {
	std::uint64_t step = 0;
	MomentPlace place;
	std::shared_ptr<const std::vector<std::uint8_t>> state;  // Game::save
	std::vector<std::uint8_t> memory{};  // what play's screens keep outside it (PlaySteps::memory); empty: not known
};

// The state was put in place of play's own, not stepped to: a saved state loaded, or play's own way out of an error.
struct Replaced {
	std::uint64_t step = 0;    // before this step ran
	bool afterMoment = false;  // and after the moment of this step, if one was taken
	std::shared_ptr<const std::vector<std::uint8_t>> state;  // Game::save
};
// Older ones are let go: an error at every step would fill the memory.
inline constexpr std::size_t kMostReplaced = 200;

struct RingSize {
	std::uint64_t spacing = 0;  // in steps
	std::size_t places = 0;
};
inline constexpr std::array<RingSize, 4> kRings{{{1 * kPlayStepsPerSecond, 30},
												 {5 * kPlayStepsPerSecond, 60},
												 {30 * kPlayStepsPerSecond, 60},
												 {120 * kPlayStepsPerSecond, 60}}};
inline constexpr std::size_t kMostMomentBytes = std::size_t{64} << 20;

// The rings of moments, each with its own spacing, and the record beside them.
class TimeMachine {
public:
	explicit TimeMachine(std::size_t mostBytes = kMostMomentBytes) : most_(mostBytes) {}

	// The step play is at: how many it has recorded.
	[[nodiscard]] std::uint64_t step() const { return inputs_.end(); }
	// A step is about to run with `in`.
	void record(const StepInput &in) { inputs_.push(in); }
	// Whether a ring's spacing has passed, so that the caller makes the state and gives it to take().
	[[nodiscard]] bool due() const;
	void take(std::vector<std::uint8_t> state, const MomentPlace &place, std::vector<std::uint8_t> memory = {});
	// The moments of all rings, the oldest first, each step once.
	[[nodiscard]] std::vector<Moment> moments() const;
	// The state was replaced since the last step.
	void replaced(std::vector<std::uint8_t> state);
	[[nodiscard]] const std::deque<Replaced> &replacements() const { return replaced_; }
	// Play goes on from `step`: what came after it is dropped, and so is its record.
	void goBack(std::uint64_t step);
	// Play goes on from a moment of an incident: everything here is dropped, and the steps go on from `step`.
	void startAt(std::uint64_t step);
	[[nodiscard]] const InputRecord &inputs() const { return inputs_; }
	// The bytes of the states kept, each once.
	[[nodiscard]] std::size_t bytes() const;

private:
	struct Ring {
		std::deque<Moment> moments;
		std::uint64_t next = 0;  // the step from which it is due
	};
	// How many places ring `r` has for states of `size` bytes: all rings are cut alike when they would pass the limit.
	[[nodiscard]] std::size_t places(std::size_t r, std::size_t size) const;

	std::size_t most_;
	std::array<Ring, kRings.size()> rings_;
	InputRecord inputs_;
	std::deque<Replaced> replaced_;  // none from before the oldest moment
};

}  // namespace pt::apps
