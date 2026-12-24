#include "apps/play.h"

#include <optional>
#include <utility>
#include <vector>

#include "script/state_requests.h"

namespace pt::apps {

// What the frame asked to be heard, which leaves the scripts' state with it.
Game::Heard Game::heardOf(const sim::FieldState &state, const sim::FieldState &next, script::ScriptState &scripts,
						  std::vector<std::uint16_t> sounds) {
	// What the step asked to be heard leaves the state with it, for whoever plays it (nothing yet, O35).
	sounds.insert(sounds.end(), scripts.sounds.begin(), scripts.sounds.end());
	// The walk out of a door: its open as the player arrives, and its close (field-movement.md, Out of a door).
	if (next.doorExit && (next.doorExit->elapsed == 0 || next.doorExit->elapsed == sim::kExitClose)) {
		const std::uint8_t animation = next.doorExit->elapsed == 0 ? script::kDoorOpens : script::kDoorCloses;
		if (const auto sound = script::doorSound(next.doorExit->model, animation)) {
			sounds.push_back(*sound);
		}
	}
	if (next.partyUse && next.partyUse->use == sim::PartyUse::EscapeRope &&
		next.partyUse->elapsed == sim::kRopeSoundFrame) {
		sounds.push_back(sim::kRopeSound);
	}
	std::vector<std::uint16_t> liftStopped;
	if (next.lift) {
		sim::LiftSounds lift = sim::liftSounds(*next.lift);
		sounds.insert(sounds.end(), lift.started.begin(), lift.started.end());
		liftStopped = std::move(lift.stopped);
	}
	if (state.partyUse && state.partyUse->use == sim::PartyUse::EscapeRope && !next.partyUse) {
		ropeEnded_ = next.frames;
	}
	std::vector<std::uint16_t> cries = std::move(scripts.cries);
	std::vector<std::uint16_t> stopped = std::move(scripts.soundsStopped);
	stopped.insert(stopped.end(), liftStopped.begin(), liftStopped.end());
	scripts.sounds.clear();
	scripts.cries.clear();
	scripts.soundsStopped.clear();
	return {std::move(sounds), std::move(cries), std::move(stopped)};
}

}  // namespace pt::apps
