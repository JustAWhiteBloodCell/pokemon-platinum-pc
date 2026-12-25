#pragma once

#include <cstdint>

#include "script/state.h"
#include "script/tower_records.h"
#include "sim/rng.h"

// What a new day changes in the save (docs/design/berries.md, A new day; tools/harness/day_change.py).
namespace pt::sim::daily {

// The daily routine, once for the `days` that passed, with the player in `zone`: the daily flags, the countdown, the
// group records' numbers, today's number (ScriptState::dayNumber), the Battle Tower's day seed made from it, and what it
// draws from the field's generator. `savedPoints` is the save's Tower points record, for a state that has not changed its
// own yet. Refused: a variable or flag the state does not hold.
script::Result<void> pass(script::ScriptState &scripts, Lcg &field, std::uint16_t zone, std::uint32_t days,
						  const script::TowerPoints &savedPoints);

}  // namespace pt::sim::daily
