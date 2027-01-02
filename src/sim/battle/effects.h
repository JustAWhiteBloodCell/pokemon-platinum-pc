#pragma once

#include <array>
#include <cstdint>

#include "sim/battle/party.h"

// Move effects and the checks around them (battle.md, A move's draws).
namespace pt::sim::battle {

// Whether `battler` is fully kParalysed as its move begins; draws only when it is kParalysed (battle.md, Paralysis).
[[nodiscard]] bool cannotMove(Lcg &rng, const Battler &battler);

// The draw of a move's added chance after it hits: below the chance, doubled by the user's Serene Grace (battle.md,
// Abilities at an added chance).
[[nodiscard]] bool chancePasses(Lcg &rng, const Battler &user, const formats::move::Move &move);

// A paralysis-chance move's draw after it hits (battle.md, Paralysis): true when it kParalysed the target, and
// Synchronize paralyses `user` too. A target with a status, or knocked out, still takes the draw.
[[nodiscard]] bool chanceToParalyse(Lcg &rng, Battler &user, Battler &target, const formats::move::Move &move,
                                    Weather weather = Weather::None);

// Whether `battler` sleeps through its move: the counter falls by 1, or by up to 2 with Early Bird, with no draw, and at
// 0 it wakes and moves (battle.md, Sleep).
[[nodiscard]] bool sleeps(Battler &battler);

// Whether an uproar keeps `battler` awake: any battler's, unless it has Soundproof (battle-moves-3.md, Uproar).
[[nodiscard]] bool keptAwake(const BattleState &state, const Battler &battler);

// What becomes of a frozen `battler` as it uses `move` (battle.md, Freeze): one draw, 1 in 5 thaws, and
// Flame Wheel, Sacred Fire and Flare Blitz thaw it whatever the draw. None for a battler not frozen, with no draw.
enum class Frost : std::uint8_t { None, Stays, Thaws, Melts };  // Melts: by such a move
[[nodiscard]] Frost frostOf(Lcg &rng, Battler &battler, const formats::move::Move &move);

// Ice Fang's freeze chance after a hit (battle.md, Freeze): one draw, made for a target knocked out too.
[[nodiscard]] Result<bool> chanceToFreeze(Lcg &rng, const Battler &user, Battler &target,
                                          const formats::move::Move &move);

// A status move's effect on `target` once it lands (battle.md, Sleep; Paralysis): false when it fails on a target
// with a status. Sleep draws its length. Refused: the abilities and types that block it, until measured.
[[nodiscard]] Result<bool> inflict(Lcg &rng, const Battler &user, Battler &target, const formats::move::Move &move,
                                   const formats::move::TypeTable &types, Weather weather = Weather::None);

// What a drain move's user regains for `dealt` HP of damage (battle.md, Drain).
[[nodiscard]] std::uint16_t drained(const Battler &user, Hold hold, std::uint16_t dealt);

// A confused battler's turn as its move begins (battle.md, Confusion): the counter falls, and while it lasts a draw
// decides whether it hurts itself instead of moving. True when it did. Refused: a battler that knocks itself out.
[[nodiscard]] Result<bool> hurtsItself(Lcg &rng, Battler &battler, const formats::move::TypeTable &types);

// Confuses `target` for 2-5 turns, drawing the length (battle.md, Confusion). Refused: Own Tempo.
[[nodiscard]] bool confuseTarget(Lcg &rng, const Battler &user, Battler &target);

// A flinch-chance move's draw after it hits (battle.md, Flinching): true when the target loses its move this turn,
// if it has not moved. The draw is made for a target knocked out too.
[[nodiscard]] bool chanceToFlinch(Lcg &rng, const Battler &user, const Battler &target, const formats::move::Move &move);

// A confusion-chance move's draw after it hits (battle.md, Confusion): true when it confused the target.
[[nodiscard]] Result<bool> chanceToConfuse(Lcg &rng, const Battler &user, Battler &target, const formats::move::Move &move);

// A burn or poison chance's draw after a hit, and the status it gives (battle.md, Burn and poison).
// A stat-drop chance after a hit (battle-moves-2.md, Stat drops by chance): one draw, then the stage falls by 1
// unless the target is down, at stage 0, or kept by Keen Eye. Refused: the abilities that change or block it,
// until measured.
[[nodiscard]] Result<bool> chanceToLower(Lcg &rng, const Battler &user, Battler &target,
                                        const formats::move::Move &move, bool misted);

// Battler `b`'s held item's heal (battle-moves.md, Held items): at half the maximum HP or less, a berry heals
// and is used up, with no draw, and BattleState::usedItem keeps it for Recycle. The HP it gave back; 0 for a
// battler down, above half, or holding none.
[[nodiscard]] std::uint16_t heldHeal(BattleState &state, std::uint8_t b, const Data &data);

[[nodiscard]] bool chanceToBurnOrPoison(Lcg &rng, Battler &user, Battler &target,
                                       const formats::move::Move &move, Weather weather = Weather::None);

// The HP poison or a burn takes at the turn's end: an eighth of the maximum, at least 1; 0 without them.
[[nodiscard]] std::uint16_t residual(Battler &b);

// A trap's turn end (battle-moves.md, Wrap and Bind): the counter falls by 1 and, while it is not 0, the
// battler loses a sixteenth of its maximum HP, at least 1. Returns the HP to lose. Refused: Magic Guard.
[[nodiscard]] Result<std::uint16_t> squeeze(Battler &b);

// Wrap's or Bind's hold after a hit on a standing target not already held: the length draw, r % 4 + 3.
void hold(Lcg &rng, Battler &target, bool longest = false);

// Whether the target's ability keeps a foe from lowering `stage` (battle.md, Stat-stage moves): Keen Eye its accuracy,
// Hyper Cutter its attack, Clear Body and White Smoke each of them.
[[nodiscard]] bool keptByAbility(const Battler &target, Stage stage);

// Whether `battler` is one of the battle's and has HP left.
[[nodiscard]] bool standing(const BattleState &state, std::uint8_t battler);

// A pass (battle-doubles.md, Double battles: passes): Trace's pick, a draw for each battler, standing or not, whose foes
// all stand without an ability Trace refuses; none in a single battle with a battler down. A holder of Trace takes its
// foe's ability, and the pass begins again (battle.md, Trace).
using Copied = std::array<bool, 4>;   // the battlers whose Trace copied
[[nodiscard]] Copied tracePass(BattleState &state);

// What the screens on `target`'s side make of a physical and a special move at it: 2/3 in a double battle while both
// battlers of that side stand, else a half (battle-moves.md, Reflect and Light Screen).
[[nodiscard]] Screens screensAt(const BattleState &state, std::uint8_t target);
// The pass after a move, with the weather or Intimidate a holder of Trace copied.
void pass(BattleState &state);
void passFallen(BattleState &state);
// Takes back the draws of a pass just made in which no Trace copied. Every handler of a move makes the pass that ends it, some 190
// of them, so what acts between a move and that pass takes it back and makes it again (held_acts.cpp, afterMove).
void unpass(BattleState &state);
// The pass as a battler comes in: all that a copied ability does then.
void arrivalPass(BattleState &state, const Data &data);
// The foe a move with no chosen target strikes, one draw while both stand (effects_conditions.cpp).
std::uint8_t pickFoe(BattleState &s, std::uint8_t who);

// `battler` takes `ability` until it leaves; the one it came in with is kept (battle.md, Trace).
void giveAbility(BattleState &state, std::uint8_t battler, std::uint8_t ability);

// A message names `battler`'s ability, which the trainer's AI remembers until it faints or leaves (battle.md, The AI's
// memory of an ability).
void showAbility(BattleState &state, std::uint8_t battler);

// The holds `battler` has on others end, as it faints or leaves (battle-moves.md, Wrap and Bind), and so does
// every infatuation with it (battle.md, Infatuation).
void let(BattleState &state, std::uint8_t battler);
// Battler `battler`'s Intimidate as it comes in (battle.md, Abilities): each foe standing loses an Attack
// stage, unless Clear Body, White Smoke or Hyper Cutter keeps it or it is at the floor. No draw.
void intimidate(BattleState &state, std::uint8_t battler);
// A battler's abilities as it comes in: its weather (Drizzle, Sand Stream, Drought, Snow Warning), then
// Intimidate, then Forewarn's draws (battle.md, Abilities).
void arrive(BattleState &state, std::uint8_t battler, const Data &data);
// In a double battle a battler at 0 HP is reset at once, its holds end and the experience is given
// (battle-doubles.md, Double battles: the end); a single battle ends instead, and nothing is done here.
[[nodiscard]] Result<void> knockedOut(BattleState &state, std::uint8_t battler, const Data &data, Turn &turn);

// The Lock-On on `battler` and by it end, as it leaves (battle-moves.md, Lock-On).
void unlock(BattleState &state, std::uint8_t battler);

// A battler's reserves: the trainer's, or the player's bench, and the place of the one out.
struct Bench {
	std::uint8_t &count;
	std::array<Battler, 5> &member;
	std::array<std::uint8_t, 5> &place;
	std::uint8_t &out;
	std::uint8_t &party;
};
Bench benchOf(BattleState &s, std::uint8_t battler);
// Whether the battler's partner is of the same trainer, in one party; and that partner's place in it.
bool sharesParty(const BattleState &s, std::uint8_t battler);
// Which of BattleState::fallen is the battler's party.
std::uint8_t fallenParty(const BattleState &s, std::uint8_t battler);
std::uint8_t placeBeside(BattleState &s, std::uint8_t battler);

// `battler` goes out for its side's reserve `index` (the trainer's, or the player's bench): the one going out
// keeps its HP and PP and takes its place among the reserves again, in party order, and the newcomer comes in
// with nothing of the one before it kept (battle.md, The trainer's switch-out test; battle-moves.md, Roar and
// Whirlwind). No draws.
void swapIn(BattleState &state, std::uint8_t battler, std::size_t index, const Data &data);

// The weather whose effects hold: none while a standing battler has Cloud Nine or Air Lock (battle.md,
// Sandstorm).
[[nodiscard]] Weather weatherAt(const BattleState &state);
// Whether `ability` works in `weather` (battle-moves.md, Sunny Day; Rain Dance and Hail).
[[nodiscard]] bool weatherAbility(Weather weather, std::uint8_t ability);
// Whether a battler with `ability` is refused while `weather` is up: what the ability does there is not measured.
[[nodiscard]] bool weatherRefused(Weather weather, std::uint8_t ability, bool doubles);
// The weather a weather move sets, None for any other move (battle-moves.md, Sandstorm; Sunny Day; Rain Dance
// and Hail).
[[nodiscard]] Weather weatherSetBy(std::uint16_t effect);
// The weather an ability brings as its holder comes in, None for any other ability (battle.md, Abilities).
[[nodiscard]] Weather weatherBroughtBy(std::uint8_t ability);
// `user` as its own move's damage reads it in `weather`: a Flower Gift holder's Attack x 15 / 10 in sun
// (battle-moves-2.md, Flower Gift).
[[nodiscard]] Battler strikingIn(Weather weather, Battler user);
// `target` as the damage of `user`'s move reads it in `weather`: a Rock type's Special Defence x 15 / 10 in sand
// (battle.md, Sandstorm), and a Flower Gift holder's in sun, unless the user has Mold Breaker.
[[nodiscard]] Battler bracedIn(Weather weather, const Battler &user, Battler target);
// The same two in the weather that holds in `state`.
[[nodiscard]] Battler striking(const BattleState &state, std::uint8_t user);
[[nodiscard]] Battler braced(const BattleState &state, std::uint8_t user, std::uint8_t target);
// Whether `target`'s Sand Veil cuts `user`'s accuracy: in sand, unless the user has Mold Breaker (battle.md,
// Sandstorm).
[[nodiscard]] bool veiled(const BattleState &state, std::uint8_t user, std::uint8_t target);

// What `battler`, just come in, loses to Stealth Rock on its side (battle-moves.md, Stealth Rock): its
// maximum HP over the share for the chart's Rock score against it, at least 1; nothing with Magic Guard or at
// a score of 0. A faint from it is refused.
[[nodiscard]] Result<std::uint16_t> rocksIn(const BattleState &state, std::uint8_t battler, const Data &data);
// The HP it loses to Spikes there (battle-moves-4.md, Spikes).
[[nodiscard]] Result<std::uint16_t> prickedIn(const BattleState &state, std::uint8_t battler);

// Toxic Spikes on the side of `battler`, just come in (battle-moves-3.md, Toxic Spikes), with no draw:
// poisoned at one layer, badly at two; not for a Flying type, Levitate, one with a status, a Steel type,
// Magic Guard, Immunity, Leaf Guard in sun or a side under Safeguard. A Poison type on the ground takes the layers up.
// Gravity is refused.
[[nodiscard]] Result<void> spikesIn(BattleState &state, std::uint8_t battler);

// `battler`'s speed in the turn-order compare: orderSpeed, doubled while Tailwind blows on its side (battle.md,
// Tailwind).
[[nodiscard]] std::uint32_t turnSpeed(const BattleState &state, std::uint8_t battler, HoldTable holds);

// A turn-order compare's record of each standing battler's speed, which Gyro Ball reads (battle-moves.md,
// Gyro Ball).
void noteSpeeds(BattleState &state, HoldTable holds = {});

// Whether move `move` is blocked for `battler`: a battler on the other side has Imprison's mark and knows it, standing or
// not (battle-moves.md, Imprison).
[[nodiscard]] bool imprisoned(const BattleState &state, std::uint8_t battler, std::uint16_t move);

// Whether the engine plays move `move`: a handler for its effect that plays its target field. Refused with the effect
// or target field named.
[[nodiscard]] Result<void> played(std::uint16_t move, const Data &data);
// Whether move `move` is played in a double battle if `doubles`, else in a single one: some families are measured
// in one only (effects_internal.h, Battles). An unknown move is not.
[[nodiscard]] bool playedIn(std::uint16_t move, const Data &data, bool doubles);

// One battler's move (docs/design/battle-engine.md, Hooks): the before-move hooks, a pass when it does not move, its
// PP, then its effect's handler with the passes after it. `speedOrder` is the battlers by speed, for a move that
// reaches more than one.
[[nodiscard]] Result<void> act(BattleState &state, std::uint8_t who, Choice choice, const Data &data,
                               const std::array<std::uint8_t, 4> &speedOrder, Turn &turn);

// Pursuit at a battler switching out (battle-moves.md, Pursuit): the pursuer's PP, then a critical and a
// random factor with no accuracy draw, at double power, and a pass. The pursuer does not act again that turn.
[[nodiscard]] Result<void> pursue(BattleState &state, std::uint8_t who, std::uint8_t slot, std::uint8_t target,
                                  const Data &data, Turn &turn);
// Asleep or frozen it does not chase, and its move comes at its place.
[[nodiscard]] bool dozes(const Battler &battler);
// The same in a single battle, where `who`'s move from `slot` may be another: whether it was Pursuit and played.
[[nodiscard]] Result<bool> chases(BattleState &state, std::uint8_t who, std::uint8_t slot, const Data &data, Turn &turn);

// The trainer's reserve at `at` no longer waits.
void leaveReserve(BattleState &state, std::size_t at);
// One that Pursuit felled as it left is no reserve; its moves stay Assist's (battle-moves-2.md, Assist).
void dropFallen(BattleState &state);

// Future Sight's step at a turn's end (battle-moves.md, Future Sight): the countdowns fall, and one at 0
// lands.
[[nodiscard]] Result<void> foreseenLanding(BattleState &state, const Data &data, Turn &turn);

}  // namespace pt::sim::battle
