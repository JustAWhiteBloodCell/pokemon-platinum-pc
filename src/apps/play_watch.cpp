// The Pokétch in play (docs/design/poketch.md): what the panel changes in the state, and its draws.

#include "apps/play.h"

namespace pt::apps {

void Game::changeWatch(const script::watch::Change &change) { script::watch::apply(scripts_.watch, change, now().month); }

// The DS's apps draw from the game's Mersenne twister (the explainer's reading, `likely`); play's twister is that one.
std::uint32_t Game::watchDraw() { return twister_.next(); }

// The explainer's reading (`likely`): outdoors (the zone's grid is the overworld's) the live tile, else save section
// 6's escape location, which play keeps as `escape`.
std::optional<std::array<std::int32_t, 2>> Game::overworldTile() const {
	const auto outdoors = world_->outdoors(state_.zone);
	if (outdoors && *outdoors) {
		return std::array{state_.x, state_.z};
	}
	if (state_.escape) {
		return std::array{state_.escape->x, state_.escape->z};
	}
	return std::nullopt;
}

}  // namespace pt::apps
