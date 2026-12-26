#pragma once

// A status that ends by a held berry, by Shed Skin or by Hydration (battle-moves.md, Held items; battle.md, Shed Skin and
// Hydration).

#include "sim/battle/data.h"
#include "sim/battle/state.h"

#include <cstdint>

namespace pt::sim::battle {

// The check after every action, a switch and an item too: each battler standing eats the held berry that cures what it has,
// with no draw. Told in Turn::halts, before the next action's.
void eatCures(BattleState &state, const Data &data, Turn &turn);

// At the turn's end, `ability` ends its holder's status: Hydration's always, Shed Skin's by a draw, 3 in 10.
void cureByAbility(BattleState &state, std::uint8_t b, Ability ability, Turn &turn);

}  // namespace pt::sim::battle
