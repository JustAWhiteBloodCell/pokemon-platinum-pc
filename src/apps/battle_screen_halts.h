#pragma once

// Why a battler does not move, and what its status does as its move comes (docs/design/battle-view.md, Halts): shared by the
// single and the double battle's screens, and by nothing else.

#include "apps/battle_screen_stages.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace pt::apps::battle_parts {

// The lines, sounds and drains of the turn's halts that come before its action `at`; `hp`, by battler, is what the beats
// have left each. `bitten`: in their place, what the berry action `at` ate gave its user.
void tellHalts(const StageTeller &teller, const sim::battle::Turn &turn, std::size_t at, std::span<std::uint16_t> hp, bool bitten = false);

// The line of battler `b` where `action`'s hit thawed or woke it.
void tellRoused(const StageTeller &teller, const sim::battle::Action &action, std::uint8_t b);

// Battler `b` falls: its cry, its drop and its line.
void tellFall(const StageTeller &teller, std::uint8_t b);

}  // namespace pt::apps::battle_parts
