#pragma once

// What the battle says as a Pokémon comes in (docs/design/battle-view.md, What is said as one comes in): shared by the single
// and the double battle's screens, and by nothing else.

#include "apps/battle_screen_stages.h"

#include <cstdint>
#include <span>

namespace pt::apps::battle_parts {

// The HP `in`, who has just come in at place `b`, lost to Spikes and the rocks on its side.
[[nodiscard]] std::uint16_t lostToHazards(const BattleState &state, std::uint8_t b, const Battler &in);

// The lines of battler `b` as it comes in with `hp`: Toxic Spikes, Spikes and Stealth Rock, whose losses are drained from that, then its
// ability; Intimidate at each of `foes` in turn.
void tellComing(const StageTeller &teller, std::uint8_t b, std::span<const std::uint8_t> foes, const BattleState &state,
				std::uint16_t hp);

// Healing Wish: its user's bar empties and it falls, and who comes in for it is whole again, in `hp` too.
void tellWished(const StageTeller &teller, std::uint8_t b, std::span<std::uint16_t> hp);
void tellWish(const StageTeller &teller, std::uint8_t b, std::span<std::uint16_t> hp);

// The same as tellComing for one that a move brought in at place `b`, in `hp` too; `dragged` out by Roar or Whirlwind, which is said first.
void tellBrought(const StageTeller &teller, std::uint8_t b, bool dragged, std::span<const std::uint8_t> foes, const BattleState &state,
				 std::span<std::uint16_t> hp);

// The same for each battler of `state`, by speed, as a battle opens.
void tellOpeners(const StageTeller &teller, const BattleState &state);

}  // namespace pt::apps::battle_parts
