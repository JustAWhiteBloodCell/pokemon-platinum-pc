// The Pokétch in play (docs/design/poketch.md): what the panel changes in the state, and its draws.

#include "apps/play.h"

namespace pt::apps {

void Game::changeWatch(const script::watch::Change &change) { script::watch::apply(scripts_.watch, change, now().month); }

// The DS's apps draw from the game's Mersenne twister (the explainer's reading, `likely`); play's twister is that one.
std::uint32_t Game::watchDraw() { return twister_.next(); }

}  // namespace pt::apps
