#pragma once

// An incident's inputs played again, step by step, against the moments it kept (docs/design/time-machine.md, Finding the
// fix). Whoever runs it makes each step with PlaySteps: --replay as fast as it goes, --incident in the window.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "apps/incident.h"
#include "apps/pt_play_steps.h"

namespace pt::play {

class Replay {
public:
	// `incident` must outlive it.
	explicit Replay(const apps::Incident &incident) : incident_(&incident) {}

	// Puts `game` at the last whole moment that is not after step `from`, or at the first. When no moment loads, as
	// after a change of the state's version, the game stays as it is (at the incident's battery save) and only the
	// inputs are played: exact() is then false. An error when `game` has no such start either.
	[[nodiscard]] rom::Result<void> start(apps::Game &game, PlaySteps &steps, std::uint64_t from = 0);

	[[nodiscard]] bool exact() const { return exact_; }
	// Why the menus' cursors start afresh, when the moment does not hold them for this engine.
	[[nodiscard]] const std::optional<std::string> &forgot() const { return forgot_; }
	[[nodiscard]] std::uint64_t step() const { return step_; }  // the step to run next
	[[nodiscard]] bool done() const { return step_ >= incident_->inputs.end(); }
	// What step() is given; none when done.
	[[nodiscard]] std::optional<apps::StepInput> input() const { return incident_->inputs.at(step_); }
	// The step has run: what replaced the state after it does so again, and the state is compared with the moment kept
	// there. An error when a replacing state does not load.
	[[nodiscard]] rom::Result<void> stepped(apps::Game &game, PlaySteps &steps);

	struct Difference {
		std::uint64_t step = 0;
		std::size_t at = 0;                // the first byte that differs
		std::size_t bytes = 0, kept = 0;   // both states' sizes
		std::uint64_t lastSame = 0;        // the last moment before it that was equal, or the start
	};
	// After the first difference nothing is compared any more: every later state follows from it.
	[[nodiscard]] const std::optional<Difference> &difference() const { return difference_; }
	[[nodiscard]] std::size_t same() const { return same_; }  // the moments met that were equal

private:
	// The states that replaced play's at step_, those before its moment or those after.
	[[nodiscard]] rom::Result<void> replace(apps::Game &game, PlaySteps &steps, bool afterMoment);
	void compare(const apps::Game &game, const apps::IncidentMoment &moment);

	const apps::Incident *incident_;
	bool exact_ = true;
	std::optional<std::string> forgot_;
	std::uint64_t step_ = 0, lastSame_ = 0;
	std::size_t moment_ = 0;  // the next to meet
	std::size_t same_ = 0;
	std::optional<Difference> difference_;
};

}  // namespace pt::play
