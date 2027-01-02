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

// The power of a move of `type` and `kind` after the user's type booster, Muscle Band, Wise Glasses or an item of its species.
[[nodiscard]] std::uint64_t boostedPower(Hold hold, std::uint16_t species, std::uint8_t type, std::uint8_t kind, std::uint64_t power);
// The user's Attack or Sp. Atk, whichever `physical` names, after a Choice item or one of its species.
[[nodiscard]] std::uint32_t heldAttack(Hold hold, std::uint16_t species, bool physical, std::uint32_t stat);
// The target's Defence or Sp. Def, whichever `physical` names, after an item of its species.
[[nodiscard]] std::uint32_t heldDefence(Hold hold, std::uint16_t species, bool physical, std::uint32_t stat);
// The stages the user's item adds to its chance of a critical hit.
[[nodiscard]] std::size_t heldCriticalStages(Hold hold, std::uint16_t species);
// `speed`, in the order of a turn, after the holder's item.
[[nodiscard]] std::uint32_t heldSpeed(Hold hold, std::uint16_t species, std::uint32_t speed);
// What a move or roots give their holder of `amount`, after a Big Root.
[[nodiscard]] std::uint32_t rootedHeal(Hold hold, std::uint32_t amount);
// The turns a screen or `set` weather lasts at its user's item.
[[nodiscard]] std::uint8_t screenTurns(Hold hold);
[[nodiscard]] std::uint8_t weatherTurns(Hold hold, Weather set);
// Whether `b`'s item puts it first at the value `draw`: a Quick Claw by it, a Custap Berry low on HP.
[[nodiscard]] bool goesFirst(const Battler &b, Hold hold, std::uint16_t draw);
// The damage of a move used again and again with a Metronome.
[[nodiscard]] std::uint64_t againDamage(const Battler &b, Hold hold, std::uint64_t damage);
// The HP a berry waits for: a share of the most, or half with Gluttony.
[[nodiscard]] std::uint32_t pinchLine(const Battler &b, Hold hold);
// Whether one of the parts here plays the effect.
[[nodiscard]] bool heldActs(HoldEffect effect);
// Whether the item holds its user to the first move it used.
[[nodiscard]] bool choiceItem(HoldEffect effect);
// Whether that move has no PP left, so that the holder struggles.
[[nodiscard]] bool heldToSpent(const Battler &b, std::uint16_t chosen, HoldTable holds);
// The move a Choice item holds `b` to, if `chosen` (BattleState::chosen) is still one of its own; 0 for none.
[[nodiscard]] std::uint16_t heldTo(const Battler &b, std::uint16_t chosen, HoldTable holds);

}  // namespace pt::sim::battle
