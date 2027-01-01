// What the item a battler holds does to its moves, its speed and the moves at it (battle-moves.md, Held items).
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "sim/battle/constants.h"
#include "sim/battle/data.h"

namespace pt::sim::battle {

// A held item's effect and the parameter its record gives it.
struct Hold {
	HoldEffect effect = HoldEffect::None;
	std::uint8_t parameter = 0;
};
// Data::holds: by item, its hold effect and parameter.
using HoldTable = std::span<const std::array<std::uint8_t, 2>>;
// What `b`'s item does now: nothing for none, by Klutz or under Embargo.
[[nodiscard]] Hold heldBy(const Battler &b, HoldTable holds);

// The items of a move's user and of its target.
struct Holds {
	Hold user{}, target{};
};
[[nodiscard]] Holds holdsOf(const Battler &user, const Battler &target, HoldTable holds);

// The move's power after the user's type booster, Muscle Band or Wise Glasses.
[[nodiscard]] std::uint64_t boostedPower(Hold hold, std::uint8_t type, std::uint8_t kind, std::uint64_t power);
// The user's Attack or Sp. Atk, whichever `physical` names, after a Choice item.
[[nodiscard]] std::uint32_t choiceStat(Hold hold, bool physical, std::uint32_t stat);
// The stages the user's item adds to its chance of a critical hit.
[[nodiscard]] std::size_t heldCriticalStages(Hold hold);
// `speed`, in the order of a turn, after the holder's item.
[[nodiscard]] std::uint32_t heldSpeed(Hold hold, std::uint32_t speed);
// Whether a Quick Claw puts its holder first at the value `draw`.
[[nodiscard]] bool goesFirst(Hold hold, std::uint16_t draw);
// Whether one of the parts here plays the effect.
[[nodiscard]] bool heldActs(HoldEffect effect);
// Whether the item holds its user to the first move it used.
[[nodiscard]] bool choiceItem(HoldEffect effect);
// Whether that move has no PP left, so that the holder struggles.
[[nodiscard]] bool heldToSpent(const Battler &b, std::uint16_t chosen, HoldTable holds);
// The move a Choice item holds `b` to, if `chosen` (BattleState::chosen) is still one of its own; 0 for none.
[[nodiscard]] std::uint16_t heldTo(const Battler &b, std::uint16_t chosen, HoldTable holds);

}  // namespace pt::sim::battle
