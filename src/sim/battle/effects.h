#pragma once

#include <cstdint>

#include "sim/battle/damage.h"

// Move effects and the checks around them (battle.md, A move's draws).
namespace pt::sim::battle {

// Whether `battler` is fully paralysed as its move begins; draws only when it is paralysed (battle.md, Paralysis).
[[nodiscard]] bool cannotMove(Lcg &rng, const Battler &battler);

// A paralysis-chance move's draw after it hits (battle.md, Paralysis): true when it paralysed the target, and
// Synchronize paralyses `user` too. A target with a status, or knocked out, still takes the draw.
[[nodiscard]] Result<bool> chanceToParalyse(Lcg &rng, Battler &user, Battler &target, const formats::move::Move &move);

// Whether `battler` sleeps through its move: the counter falls by 1, with no draw, and at 0 it wakes and moves
// (battle.md, Sleep).
[[nodiscard]] bool sleeps(Battler &battler);

// Whether a frozen `battler` stays frozen through its move `move` (battle.md, Freeze): one draw, 1 in 5 thaws, and
// Flame Wheel, Sacred Fire and Flare Blitz thaw it whatever the draw. False for a battler not frozen, with no draw.
[[nodiscard]] bool staysFrozen(Lcg &rng, Battler &battler, const formats::move::Move &move);

// Ice Fang's freeze chance after a hit (battle.md, Freeze): one draw, made for a target knocked out too.
[[nodiscard]] Result<bool> chanceToFreeze(Lcg &rng, const Battler &user, Battler &target,
                                          const formats::move::Move &move);

// A status move's effect on `target` once it lands (battle.md, Sleep; Paralysis): false when it fails on a target
// with a status. Sleep draws its length. Refused: the abilities and types that block it, until measured.
[[nodiscard]] Result<bool> inflict(Lcg &rng, Battler &target, const formats::move::Move &move,
                                   const formats::move::TypeTable &types);

// What a drain move's user regains for `dealt` HP of damage (battle.md, Drain).
[[nodiscard]] std::uint16_t drained(const Battler &user, std::uint16_t dealt);

// A confused battler's turn as its move begins (battle.md, Confusion): the counter falls, and while it lasts a draw
// decides whether it hurts itself instead of moving. True when it did. Refused: a battler that knocks itself out.
[[nodiscard]] Result<bool> hurtsItself(Lcg &rng, Battler &battler, const formats::move::TypeTable &types);

// Confuses `target` for 2-5 turns, drawing the length (battle.md, Confusion). Refused: Own Tempo.
[[nodiscard]] Result<void> confuseTarget(Lcg &rng, Battler &target);

// A flinch-chance move's draw after it hits (battle.md, Flinching): true when the target loses its move this turn,
// if it has not moved. The draw is made for a target knocked out too.
[[nodiscard]] Result<bool> chanceToFlinch(Lcg &rng, const Battler &user, const Battler &target,
                                          const formats::move::Move &move);

// A confusion-chance move's draw after it hits (battle.md, Confusion): true when it confused the target.
[[nodiscard]] Result<bool> chanceToConfuse(Lcg &rng, const Battler &user, Battler &target, const formats::move::Move &move);

// A burn or poison chance's draw after a hit, and the status it gives (battle.md, Burn and poison).
// A stat-drop chance after a hit (battle.md, Stat drops by chance): one draw, then the stage falls by 1 unless the
// target is down, at stage 0, or kept by Keen Eye. Refused: the abilities that change or block it, until measured.
[[nodiscard]] Result<bool> chanceToLower(Lcg &rng, const Battler &user, Battler &target,
                                        const formats::move::Move &move);

[[nodiscard]] Result<bool> chanceToBurnOrPoison(Lcg &rng, Battler &user, Battler &target,
                                               const formats::move::Move &move);

// The HP poison or a burn takes at the turn's end: an eighth of the maximum, at least 1; 0 without them.
[[nodiscard]] std::uint16_t residual(const Battler &b);

// A trap's turn end (battle.md, Wrap and Bind): the counter falls by 1 and, while it is not 0, the battler loses a
// sixteenth of its maximum HP, at least 1. Returns the HP to lose. Refused: Magic Guard.
[[nodiscard]] Result<std::uint16_t> squeeze(Battler &b);

// Wrap's or Bind's hold after a hit on a standing target not already held: the length draw, r % 4 + 3.
void hold(Lcg &rng, Battler &target);

// Whether the target's ability keeps a foe from lowering `stage` (battle.md, Stat-stage moves): Keen Eye (51) its
// accuracy. Refused: abilities said to keep other stages, until measured.
[[nodiscard]] Result<bool> keptByAbility(const Battler &target, Stage stage);

// One battler's move in a single battle (battle.md, A move's draws): the before-move checks, the move's draws and
// effect, and the draws after it.
[[nodiscard]] Result<void> play(BattleState &state, std::uint8_t who, std::uint8_t slot, const Data &data, Turn &turn);

}  // namespace pt::sim::battle
