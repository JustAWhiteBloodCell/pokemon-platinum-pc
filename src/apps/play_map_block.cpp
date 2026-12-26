// The map block's kinds in play's step (docs/design/map-blocks.md, Hooks in play's step): the Canalave Gym's lifts and
// the Veilstone Gym's bags.

#include "apps/play.h"
#include "script/tram.h"

namespace pt::apps {

namespace {

namespace map_block = sim::map_block;

// The lift's sounds (map-blocks.md, Kind 3): as the ride starts, and as it ends.
constexpr std::uint16_t kRideSound = 0x611, kArrivedSound = 0x61A;

}  // namespace

std::vector<map_block::GymModel> Game::gymModels() const {
	if (scripts_.tramStop && state_.zone >= script::kFirstTramZone && state_.zone <= script::kLastTramZone) {
		const std::int32_t z = script::tramCarries(scripts_.tramRide) ? sim::position(state_)[2] + script::kTramBehind
																	 : script::tramZ(*scripts_.tramStop, scripts_.tramRide);
		return {{script::kTramModel, {script::kTramX, script::kTramY, z}}};
	}
	if (!canalave_ || !scripts_.mapBlockBits || state_.zone != map_block::kCanalaveGym) {
		return {};
	}
	return map_block::gymModels(*canalave_, *scripts_.mapBlockBits, state_);
}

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

std::optional<sim::FieldState> Game::bagStep(const sim::FieldState &state, script::ScriptState &scripts,
											 const sim::FieldInput &pad, std::vector<std::uint16_t> &sounds) const {
	if (state.bagSlide) {
		sim::FieldState next = state;
		++next.frames;
		const map_block::BagSounds heard = map_block::slideFrame(next);
		sounds.insert(sounds.end(), heard.started.begin(), heard.started.end());
		if (heard.stopped) {
			scripts.soundsStopped.push_back(*heard.stopped);
		}
		return next;
	}
	// Kind 4's push (map-blocks.md, Kind 4): standing still, no script running, the pad held the way the player faces.
	if (!scripts.veilstoneBlock || !veilstone_ || !scripts.contexts.empty() || (pad.dx == 0 && pad.dz == 0)) {
		return std::nullopt;
	}
	// Only one axis counts, z first (sim::FieldInput).
	const sim::Facing way = pad.dz < 0   ? sim::Facing::Up
							: pad.dz > 0 ? sim::Facing::Down
							: pad.dx < 0 ? sim::Facing::Left
										 : sim::Facing::Right;
	const auto slide = map_block::bagPush(*veilstone_, state, way);
	if (!slide) {
		return std::nullopt;
	}
	sim::FieldState next = state;
	++next.frames;
	next.bagSlide = slide;
	return next;
}

void Game::liftAfter(const sim::FieldState &state, sim::FieldState &next, script::ScriptState &scripts,
					 std::vector<std::uint16_t> &sounds) const {
	if (veilstone_) {
		// Kind 4's bags (map-blocks.md, Kind 4). A state kept by an older build may have the kind in another zone.
		const bool here = scripts.veilstoneBlock && next.zone == map_block::kVeilstoneGym;
		map_block::placeBags(*veilstone_, next, here);
	}
	if (next.zone != state.zone) {
		next.liftRide.reset();
		next.bagSlide.reset();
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
