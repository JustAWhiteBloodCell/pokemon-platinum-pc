#pragma once

// What a move's hits do, what it begins and what it costs or gives its user (docs/design/battle-view.md, What a move begins): shared by the
// single and the double battle's screens, and by nothing else.

#include "apps/battle_screen_stages.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>

namespace pt::apps::battle_parts {

// The damage of a landed `action` with its lines: a bar for each strike, each after the first with the move's animation
// again (`animate`), then how the target's types take it, `factor` in percent, and how often it struck.
void tellHit(const StageTeller &teller, const sim::battle::Action &action, std::uint32_t factor, std::span<std::uint16_t> hp,
			 const std::function<void()> &animate);

// The HP a landed `action` cost or gave its user, in `hp` too, and the line of what it began, by its move's effect.
void tellBegun(const StageTeller &teller, const sim::battle::Action &action, const sim::battle::Data &data,
			   std::span<std::uint16_t> hp);

// The HP the turn's action `at` cost its user by the ability of who it touched, in `hp` too, with its line; true when it
// was its last, and its fall is still to come, after its target's.
[[nodiscard]] bool tellTouchLosses(const StageTeller &teller, const sim::battle::Turn &turn, std::size_t at, std::span<std::uint16_t> hp);

// The user's fall, where `action` took its last HP: after its target's.
void tellSpent(const StageTeller &teller, const sim::battle::Action &action, std::span<std::uint16_t> hp);

}  // namespace pt::apps::battle_parts
