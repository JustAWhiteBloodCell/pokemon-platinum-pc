#pragma once
// Poison in the field (docs/re/field-movement.md, Poison): the step chain's first link.

#include <array>
#include <cstdint>
#include <vector>

#include "sim/battle/state.h"

namespace pt::sim::poison {

// The steps counted, cut to 0 to kStride - 1; the party is hurt when the count comes back to 0.
inline constexpr std::uint16_t kStride = 4;
// The friendship change for a member left at 1 HP (event 7, the same numbers as a faint far above's, by band).
inline constexpr std::array<int, 3> kAtEndFriendship{-5, -5, -10};
// The script that cures and tells (file 211, entry 3).
inline constexpr std::uint16_t kScript = 2003;
inline constexpr std::uint16_t kSound = 1552;  // on each step that hurts

enum class Hurt : std::uint8_t {
	None,   // nobody poisoned, or not a hurting step: the chain goes on
	Shake,  // somebody lost HP, none is at 1: the picture shakes and the chain goes on
	AtEnd,  // somebody is at 1 HP: the shake, kScript starts, and the chain stops for this step
};

// One finished step: `count` goes up, and on every kStride-th each poisoned member (poison or bad poison) that is no
// egg and has HP loses 1, never below 1; each left at 1 HP loses kAtEndFriendship. No generator is drawn.
[[nodiscard]] Hurt step(std::vector<battle::Battler> &party, std::uint16_t &count);

// Command 503's test: poisoned with exactly 1 HP. `cure` clears the whole status of such a member.
[[nodiscard]] bool atEnd(const battle::Battler &member);
bool cure(battle::Battler &member);
// 503's view of the party: 1 for each member at its end (atEnd), else 0, in party order.
[[nodiscard]] std::vector<std::uint8_t> ends(const std::vector<battle::Battler> &party);

}  // namespace pt::sim::poison
