#include "apps/play.h"

#include <optional>

// Deep mud in play (field-movement.md, Deep mud): its sounds and the wild Pokémon its presses meet. The hold itself
// is the rules' (scripts/field/step.lua).
namespace pt::apps {

rom::Result<void> Game::mudStep(const sim::FieldState &state, const sim::FieldState &next,
								const script::ScriptState &scripts, sim::wild::State &wild,
								std::vector<std::uint16_t> &sounds) const {
	constexpr std::uint16_t kCaught = 0x651, kFreed = 0x652, kHop = 0x60B, kLanding = 0x647;
	// Frames of the hop that frees the player.
	constexpr std::uint16_t kMeets = 8, kLands = 14, kFree = 15;
	const bool pressed = state.mud > 0 && next.mud > state.mud;
	const bool hopping = next.motion == sim::Motion::Struggle;
	if (state.mud == 0 && next.mud == 1) {
		sounds.push_back(kCaught);
	}
	if (hopping && next.frame == 0) {
		sounds.push_back(kHop);
	} else if (hopping && next.frame == kLands) {
		sounds.push_back(kLanding);
	} else if (hopping && next.frame == kFree) {
		sounds.push_back(kFreed);
	}
	if (!pressed && !(hopping && next.frame == kMeets)) {
		return {};
	}
	auto permission = world_->permission(next.zone, next.x, next.z);
	if (!permission) {
		return std::unexpected(permission.error());
	}
	if (*permission == sim::FieldWorld::none) {
		return {};
	}
	constexpr std::int64_t kBehaviour = 0xFF;  // the permission word's low byte (maps.md)
	const auto behaviour = static_cast<std::uint8_t>(*permission & kBehaviour);
	std::optional<std::uint16_t> balls;
	if (script::flag(scripts, script::kMarshFlag).value_or(false)) {
		balls = scripts.marsh.balls;
	}
	auto met = pressed ? sim::wild::struggle(wild, *wildWorld_, next.zone, behaviour, when(next, scripts), balls)
			   : balls ? sim::wild::beginMarsh(wild, *wildWorld_, next.zone, behaviour, when(next, scripts), *balls)
					   : sim::wild::arrive(wild, *wildWorld_, next.zone, behaviour, when(next, scripts));
	return met ? rom::Result<void>{} : std::unexpected(met.error());
}

}  // namespace pt::apps
