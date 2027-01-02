// What held items do in a turn (battle-moves.md, Held items).
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "sim/battle/held_items.h"

namespace pt::sim::battle {

struct Context;

// Notes for the screen that an item acted, after the actions so far.
void tellHeld(Turn &turn, const HeldNote &note);
void tellEnd(Turn &turn, const BattleState &state, const HeldNote &note);
// The check of `who`'s item, after a move and at the turn's end: a berry it eats low on HP or PP, or White Herb. What it
// did, the item then used up.
[[nodiscard]] std::optional<HeldNote> heldCheck(BattleState &state, std::uint8_t who, const Data &data);
// The items after `who`'s move, whose actions are those from `from` on: Shell Bell and Life Orb, then the check of the
// user and of each battler the move reached, in the order it reached them, then the berries that cure.
Result<void> afterMove(BattleState &state, std::uint8_t who, std::size_t from, const Data &data, Turn &turn);
// At the turn's end: Leftovers and Black Sludge, after the check; Toxic Orb, Flame Orb and Sticky Barb, after the losses.
Result<void> leftovers(BattleState &state, std::uint8_t who, const Data &data, Turn &turn);
Result<void> orbs(BattleState &state, std::uint8_t who, const Data &data, Turn &turn);
// The damage of a hit after the target's berry against its type, which is eaten.
[[nodiscard]] std::uint16_t resisted(Context &c, std::uint8_t target, const formats::move::Move &struck, std::uint16_t damage);
// Whether the target's Focus Band or Focus Sash leaves it 1 HP at a hit that would take all of it.
// `banded`: the band's draw, which every hit makes (bandHolds).
[[nodiscard]] bool bandHolds(Context &c, std::uint8_t target);
[[nodiscard]] bool hangsOn(Context &c, std::uint8_t target, bool banded);
// After a hit of Knock Off, Bug Bite or Pluck: the target's item, lost, and what its berry gives the user.
Result<void> takeItem(Context &c, std::uint8_t target, Action &a);
// Custap Berry is eaten as it puts its holder first.
void spendCustap(BattleState &state, std::uint8_t who, const Data &data);
// Power Herb: whether the user's two-turn move strikes at once; the herb is then used up.
[[nodiscard]] bool chargesAtOnce(Context &c);
// Destiny Knot: who made its holder `target` fall in love falls in love with it.
void returnsLove(Context &c, std::uint8_t target);
// A Metronome's count as its holder uses `id` after `previous`.
void countAgain(Battler &b, Hold hold, std::uint16_t id, std::uint16_t previous);
// King's Rock's flinch after a hit, by its draw.
void kingsRock(Context &c, std::uint8_t target, const Action &a);

}  // namespace pt::sim::battle
