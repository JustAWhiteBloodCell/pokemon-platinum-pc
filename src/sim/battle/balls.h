#pragma once

#include <cstdint>

#include "rom/rom.h"
#include "sim/battle/state.h"

// What each ball makes of a catch (docs/re/battle.md, Catching).
namespace pt::sim::battle {

// The ball's factor on the foe's catch rate, in tenths. Refused: an item that is not a ball.
[[nodiscard]] rom::Result<std::uint32_t> ballTenths(const BattleState &state, std::uint16_t ball, const ThrowAt &at);

}  // namespace pt::sim::battle
