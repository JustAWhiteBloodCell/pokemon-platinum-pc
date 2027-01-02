#pragma once

// What held items say in a turn (docs/design/battle-view.md, Held items): shared by the single and the double battle's
// screens, and by nothing else.

#include "apps/battle_screen_stages.h"
#include "sim/battle/turn.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>

namespace pt::apps::battle_parts {

// What an item did: its animation, its holder's bar and its line, and the holder's fall; `hp` as tellHalts has it.
void tellHeld(const StageTeller &teller, const sim::battle::HeldNote &note, std::span<std::uint16_t> hp);

// The target's item that Knock Off knocked off or Bug Bite or Pluck ate, or that its Sticky Hold kept.
void tellTaken(const StageTeller &teller, const sim::battle::Action &action, bool knocked);

// The line of a run that an ability or an item made sure of, if `bars`, battler 0's, or its ability has one.
bool tellSlipped(const StageTeller &teller, const sim::battle::MoveBars &bars);

// Whether an item of this kind acts within a hit, so that the hit tells of it and not what comes before the action.
[[nodiscard]] bool asItStrikes(sim::battle::HeldNote::Kind kind);

// tellHit's `items` for the turn's action `at`.
[[nodiscard]] std::function<void(bool over)> struckItems(const StageTeller &teller, const sim::battle::Turn &turn, std::size_t at,
														 std::span<std::uint16_t> hp);

}  // namespace pt::apps::battle_parts
