#pragma once

#include <cstdint>

#include "sim/battle/ai.h"
#include "sim/battle/party.h"

// A single battle, one Pokémon a side, turn by turn (docs/re/battle.md). Only what the harness has shown is played;
// anything else (a move effect, a speed tie, a stage whose accuracy ratio is unmeasured, a trainer AI flag or a
// situation nobody has run) is refused with an error that names it.
namespace pt::sim::battle {

// After side `side`'s Pokémon fainted with the other standing: `newcomer` in, and its ability pass's two draws
// (battle.md, Switching, Fainting), so the battle goes on. Side 1 only in a trainer battle.
[[nodiscard]] Result<void> sendIn(BattleState &state, const Battler &newcomer, std::uint8_t side = 0);

// After the trainer's Pokémon fainted: the reserve battle::nextMember picks comes in (sendIn, side 1) and leaves the
// reserves. Returns its party place.
[[nodiscard]] Result<std::uint8_t> sendInNext(BattleState &state, const Data &data);

// One turn: the enemy's choice, the turn's opening draws, both moves in order, the closing draws. A run escapes or
// fails as battle.md, Running, says; a failed run gives the enemy its move, as a switch does (Switching). A ball
// draws for its shakes (battle.md, Catching) and, when it does not catch, gives the enemy its move as a failed run
// does. The enemy's status is taken as none, as the engine plays none. Refused: running from or throwing a ball in a
// trainer battle, switching in a trainer battle, a ball at equal speeds. An item heals the fighter at once, within its
// maximum, and the turn goes on as a failed ball's (battle.md, Healing items); refused at equal speeds and with a
// speed stage.
[[nodiscard]] Result<Turn> step(BattleState &state, const TurnInput &input, const Data &data);

// A battle's start (battle.md, "The battle's start"): the generator from `seed`, then the four draws as the battle
// opens and one ability pass's two, with a draw before and after the pass when the speeds are equal, so the first
// turn's choice is the next draw.
[[nodiscard]] BattleState begin(Kind kind, const Battler &player, const Battler &enemy, std::uint32_t seed,
                                bool criticals);

}  // namespace pt::sim::battle
