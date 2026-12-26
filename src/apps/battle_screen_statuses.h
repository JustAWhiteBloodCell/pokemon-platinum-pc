#pragma once

// The statuses a move brings, and why a move does nothing (docs/design/battle-view.md, Statuses and failures): shared by the
// single and the double battle's screens, and by nothing else.

#include "apps/battle_screen_stages.h"

#include <cstdint>
#include <span>

namespace pt::apps::battle_parts {

// Whether `action` did something to its target.
[[nodiscard]] inline bool landed(const sim::battle::Action &action) {
	return action.hit && action.outcome == sim::battle::Outcome::Lands;
}

// Why `action` did nothing; where the target's ability took it, the HP that gave, in `hp` too.
void tellFailure(const StageTeller &teller, const sim::battle::Action &action, std::span<std::uint16_t> hp);

// The statuses it brought, each with its animation's sound before its line; Rest's heals, in `hp` too.
void tellGiven(const StageTeller &teller, const sim::battle::Action &action, std::span<std::uint16_t> hp);

}  // namespace pt::apps::battle_parts
