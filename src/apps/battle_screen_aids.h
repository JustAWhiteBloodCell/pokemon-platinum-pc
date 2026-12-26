#pragma once

// What the battle says of a bag item used on a battler that is out, by the player or by a trainer (docs/design/battle-view.md,
// An item used): shared by the single and the double battle's screens, and by nothing else.

#include "apps/battle_screen_stages.h"

#include <cstdint>
#include <span>

namespace pt::apps::battle_parts {

// The lines of `aid`, with the HP it gave, in `hp` too.
void tellAid(const StageTeller &teller, const sim::battle::Turn::Aid &aid, std::span<std::uint16_t> hp);

// Those of the player's items, or of the trainers', which come after the switches.
void tellAids(const StageTeller &teller, const sim::battle::Turn &turn, bool players, std::span<std::uint16_t> hp);

}  // namespace pt::apps::battle_parts
