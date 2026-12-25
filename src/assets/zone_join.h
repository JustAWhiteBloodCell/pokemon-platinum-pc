#pragma once

#include <array>

#include "assets/zone.h"

namespace pt::assets {

// Puts `from` into `to`, moved by `by` in the scene's units: one scene of both, with what is not translucent still
// first. For a scene made without doors and props: it has a place for neither in `to`.
void join(ZoneScene &to, ZoneScene from, std::array<float, 3> by);

}  // namespace pt::assets
