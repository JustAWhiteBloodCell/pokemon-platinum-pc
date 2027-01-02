#pragma once

// A status that ends by a held berry or by an ability (battle-moves.md, Held items; battle.md, Shed Skin and Hydration; What
// keeps a status off).

#include "sim/battle/data.h"
#include "sim/battle/state.h"

#include <cstdint>

namespace pt::sim::battle {

// The check after every action, a switch and an item too: the ability of each battler standing ends the status it keeps off,
// which only Mold Breaker lets land, and then it eats the held berry that cures what it has. No draw. Told in Turn::halts, before the next action's.
// What the berry `berry` cures `b` of, ended; nothing for a berry of another kind.
std::optional<Halt> cured(Battler &b, HoldEffect berry);
void eatCures(BattleState &state, const Data &data, Turn &turn);

// At the turn's end, `ability` ends its holder's status: Hydration's always, Shed Skin's by a draw, 3 in 10.
void cureByAbility(BattleState &state, std::uint8_t b, Ability ability, Turn &turn);

}  // namespace pt::sim::battle
