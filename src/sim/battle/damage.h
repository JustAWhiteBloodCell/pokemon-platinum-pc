#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "sim/battle/data.h"
#include "sim/battle/held_items.h"

// Stat stages, type effectiveness, accuracy and the damage formula (battle.md, Damage; Stages).
namespace pt::sim::battle {

// Whether the type chart, or Magnet Rise, gives `move` no effect on `target` (battle.md, Damage;
// battle-moves.md, Magnet Rise).
// Whether Magnet Rise lifts `target` out of a Ground move's reach (battle-moves.md, Magnet Rise).
[[nodiscard]] bool lifted(const formats::move::Move &move, const Battler &target);
// The Sports' marks any of `battlers`, fainted or not, carries (battle-moves.md, Mud Sport; Water Sport).
[[nodiscard]] std::uint32_t sportsOn(std::span<const Battler> battlers);
// The move as the battle and the AI's estimate use it: an Electric move's power halved, rounded down, under Mud Sport,
// and a Fire move's under Water Sport.
// Hidden Power's type and power from `user`'s IVs; any other move as it is (battle-moves.md, Hidden Power).
[[nodiscard]] formats::move::Move hidden(const formats::move::Move &move, const Battler &user);
// Natural Gift's power and type from the berry `user` holds, by `gifts` (Data::gifts); without one, or any other
// move, as it is (battle-moves.md, Natural Gift).
[[nodiscard]] formats::move::Move gifted(const formats::move::Move &move, const Battler &user,
                                         std::span<const std::array<std::uint8_t, 2>> gifts);
// The move with an Electric move's power doubled while `user` carries Charge's mark, before the Sports (battle.md,
// Charge).
[[nodiscard]] formats::move::Move charged(const formats::move::Move &move, const Battler &user);
[[nodiscard]] formats::move::Move sported(const formats::move::Move &move, std::uint32_t sports);

// `target` as Gravity leaves it to a Ground move, which then reaches Flying types and Levitate (battle-moves.md, Gravity).
[[nodiscard]] Battler grounded(Battler target, const formats::move::Move &move, bool gravity);
[[nodiscard]] bool untouched(const formats::move::Move &move, const Battler &target, const formats::move::TypeTable &types);

// The speed the turn order compares: staged, then a quarter when kParalysed (battle.md, Paralysis).
[[nodiscard]] std::uint32_t orderSpeed(const Battler &battler);

// Whether the move lands for this accuracy draw (battle.md, "Accuracy and evasion"). Refused: a move without
// an accuracy, a combined stage whose ratio is not measured. `gravity`: the chance x 10 / 6 (battle.md,
// Gravity); `veiled`: then x 80 / 100, Sand Veil's in sand (battle-moves.md, Sandstorm).
[[nodiscard]] Result<bool> hits(const Battler &attacker, const Battler &defender, const formats::move::Move &move,
                                std::uint16_t draw, bool gravity = false, bool veiled = false, const Holds &holds = {});

// A screen on the defender's side for the move's kind (battle-moves.md, Reflect and Light Screen): none, the
// single battle's or a lone battler's half, or a double battle's 2/3 with both battlers of that side
// standing.
enum class Screened : std::uint8_t { None, Half, TwoThirds };
using Screens = std::array<Screened, 2>;  // by kReflect and kLightScreen

// The damage formula (battle.md, "Damage"), stages applied to the stats first. `random` is 85-100. `spread`:
// a double battle's 3/4 for a move that reaches more than one battler (battle-doubles.md, Double battles:
// spread moves).
// `weather`: the weather that holds, for sun's Fire and Water step (battle-moves.md, Sunny Day). `genders`:
// the attacker's and the defender's, for Rivalry (battle.md, Abilities); a Rivalry attacker without them is
// refused.
[[nodiscard]] Result<std::uint16_t> damage(const Battler &attacker, const Battler &defender,
                                           const formats::move::Move &move, const formats::move::TypeTable &types,
                                           bool critical, std::uint8_t random, bool spread = false,
                                           Screened screened = Screened::None,
                                           Weather weather = Weather::None,
                                           std::optional<Genders> genders = std::nullopt, const Holds &holds = {});

// Gyro Ball's power from the user's and the target's compared speeds (battle-moves.md, Gyro Ball): 25 times
// the target's over the user's, plus 1, at most 150. A user of speed 0 is refused.
[[nodiscard]] Result<std::uint16_t> gyroPower(std::uint32_t user, std::uint32_t target);

// Return's and Frustration's power from `user`'s friendship; a power of 0 keeps the record's
// (battle-moves.md, Frustration and Return).
[[nodiscard]] std::uint16_t friendPower(const Battler &user, const formats::move::Move &m);

// Low Kick and Grass Knot's power from the target's weight in hectograms (battle-moves.md, Low Kick and Grass
// Knot).
[[nodiscard]] std::uint16_t powerByWeight(std::uint32_t weight);

// Future Sight's damage at its use (battle-moves.md, Future Sight): the formula with no critical hit and the
// random factor, without the same-type boost or the chart.
[[nodiscard]] Result<std::uint16_t> foreseenDamage(const Battler &attacker, const Battler &defender,
                                                   const formats::move::Move &move, std::uint8_t random);

// A stat at a stage, by the stage's ratio in tenths, rounded down (battle.md, Stages).
[[nodiscard]] std::uint32_t staged(std::uint32_t stat, std::uint8_t stage);
// The game's effectiveness flags for a move of type `attack` against `defender` (battle.md, The trainer's switch-out
// test), built row by row in the chart's order. An identified defender (Foresight) skips the rows after the chart's
// mark, where Normal and Fighting do not touch a Ghost type (battle-moves-2.md, Foresight).
enum EffectivenessFlag : std::uint8_t { superFlag = 2, weakFlag = 4, noneFlag = 8 };
[[nodiscard]] std::uint8_t effectFlags(std::uint8_t attack, const std::array<std::uint8_t, 2> &defender,
                                       const formats::move::TypeTable &types, bool identified = false);
[[nodiscard]] bool superEffective(const formats::move::Move &move, const Battler &defender,
                                  const formats::move::TypeTable &types);
// The product of the chart's factors for `attack` against the defender's types, each row once, in tenths × `start`
// / 10 at each step, as the game's helper multiplies (battle.md, The trainer's next Pokémon).
[[nodiscard]] std::uint32_t typeScore(std::uint8_t attack, const std::array<std::uint8_t, 2> &defender,
                                      const formats::move::TypeTable &types, std::uint32_t start);

}  // namespace pt::sim::battle
