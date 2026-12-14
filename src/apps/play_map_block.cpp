// The map block's kinds in play's step (docs/design/map-blocks.md, Hooks in play's step): the Canalave Gym's lifts.

#include "apps/play.h"

namespace pt::apps {

namespace {

namespace map_block = sim::map_block;

// The lift's sounds (map-blocks.md, Kind 3): as the ride starts, and as it ends.
constexpr std::uint16_t kRideSound = 0x611, kArrivedSound = 0x61A;

}  // namespace

std::optional<sim::FieldState> Game::liftStep(const sim::FieldState &state, script::ScriptState &scripts,
											  std::vector<std::uint16_t> &sounds) const {
	if (!state.liftRide || !canalave_ || !scripts.mapBlockBits) {
		return std::nullopt;
	}
	sim::FieldState next = state;
	++next.frames;
	if (!map_block::rideFrame(*canalave_, *scripts.mapBlockBits, next)) {
		sounds.push_back(kArrivedSound);
	}
	return next;
}

void Game::liftAfter(const sim::FieldState &state, sim::FieldState &next, script::ScriptState &scripts,
					 std::vector<std::uint16_t> &sounds) const {
	if (next.zone != state.zone) {
		next.liftRide.reset();
		return;
	}
	// Kind 3's step hook (map-blocks.md, Kind 3): a walk that ends on a lift's tile, at its height, rides it.
	const bool moving = state.motion == sim::Motion::Walk || state.motion == sim::Motion::Run;
	const bool stepped = moving && next.motion == sim::Motion::Stand && (state.x != next.x || state.z != next.z) &&
						 scripts.contexts.empty();
	if (!stepped || !canalave_ || !scripts.mapBlockBits || next.liftRide) {
		return;
	}
	if (const auto lift = map_block::liftAt(*canalave_, *scripts.mapBlockBits, next)) {
		map_block::startRide(next, *scripts.mapBlockBits, *lift);
		sounds.push_back(kRideSound);
	}
}

}  // namespace pt::apps
