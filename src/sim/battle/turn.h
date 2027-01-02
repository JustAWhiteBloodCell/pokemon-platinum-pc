#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "sim/battle/ai.h"
#include "sim/battle/party.h"

// A battle turn by turn, of 2 battlers or 4 (docs/re/battle.md; docs/design/battle-engine.md, One engine). Only what
// the harness has shown is played; anything else (a move effect, a stage whose accuracy ratio is unmeasured, a trainer
// AI flag or a situation nobody has run) is refused with an error that names it.
namespace pt::sim::battle {

// After side `side`'s Pokémon fainted with the other standing: `newcomer` in, and its ability pass's two draws
// (battle.md, Switching, Fainting), so the battle goes on, poisoned first by Toxic Spikes on its side
// (battle-moves.md, Toxic Spikes). Side 1 only in a trainer battle.
[[nodiscard]] Result<void> sendIn(BattleState &state, const Battler &newcomer, const Data &data,
                                  std::uint8_t side = 0);

// The player's free switch that the SHIFT style offers after the trainer's send-in (battle.md, Battle style):
// `newcomer` takes side 0 as sendIn puts it, with no ability pass and no draw. Refused: a battle that is over or not a
// trainer's, and a newcomer that cannot fight.
[[nodiscard]] Result<void> shiftIn(BattleState &state, const Battler &newcomer, const Data &data);

// After the trainer's Pokémon fainted: the reserve battle::nextMember picks comes in (sendIn, side 1) and leaves the
// reserves. Returns its party place.
[[nodiscard]] Result<std::uint8_t> sendInNext(BattleState &state, const Data &data);

// Whether battler `b` can't be switched out by choice: rooted, under Mean Look, bound, or beside a trapping ability of a foe
// (battle.md, Kept in). step refuses such a switch; Baton Pass and U-turn do not ask.
[[nodiscard]] bool mustStay(const BattleState &state, std::uint8_t b);

// What stops battler 0 from running from wild Pokémon: the foe whose ability it is, or none for a hold, a binding move or
// its own roots. Run Away is not stopped. A single battle's step plays no turn for such a run; the player is asked again.
struct Barred {
	std::optional<std::uint8_t> by;
};
[[nodiscard]] std::optional<Barred> runBarred(const BattleState &state);

// Why the move menu does not take a move, the first that holds (battle-view.md, A barred move); Spent: no PP.
enum class MoveBar : std::uint8_t { Disabled, Tormented, Taunted, Imprisoned, HealBlocked, Choice, Spent };
struct MoveBars {
	std::array<std::optional<MoveBar>, 4> of{};  // by slot; none for an empty one
	bool none = false;                           // no slot is left, so that Fight is Struggle
	std::optional<std::uint8_t> held;            // the slot Fight plays at once: Encore's, or of a move under way
	std::uint16_t only = 0;                      // the move its Choice item holds it to, or 0
	std::uint8_t heldTarget = 0;                 // whom its last use was aimed at
	HoldEffect frees = HoldEffect::None;         // what it holds: a Shed Shell lets it switch and a Smoke Ball run, from mustStay and runBarred
};
[[nodiscard]] MoveBars moveBars(const BattleState &state, std::uint8_t battler, const Data &data);

// One turn; a refused turn changes nothing. In a single battle: the enemy's choice, the turn's opening draws, both moves in order, the closing draws. A run escapes or
// fails as battle.md, Running, says; a failed run gives the enemy its move, as a switch does (Switching). A ball
// draws for its shakes (battle.md, Catching) and, when it does not catch, gives the enemy its move as a failed run
// does. The enemy's status is taken as none, as the engine plays none. Refused: running from or throwing a ball in a
// trainer battle, switching in a trainer battle, a ball at equal speeds. An item heals the fighter at once, within its
// maximum, and the turn goes on as a failed ball's (battle.md, Healing items); refused at equal speeds and with a
// speed stage.
// In a double battle: both enemies' choices, the turn order by priority and speed with a draw for each exact tie, the
// turn's opening draws, each battler's move, and the closing draws. With a player battler down and `playerReserves`
// left, the turn stops before its second closing sort with that battler `replacing`, and replace plays the rest. When a foe
// faints, each standing player battler gets its share of the experience at once (gain, shared between them), so a
// level-up changes the moves after it. Refused: a run, switch, ball or item, a held item, an aim at the ally, three
// battlers down, a move with no effect on its target, a replacement waiting, and what gain refuses.
[[nodiscard]] Result<Turn> step(BattleState &state, const TurnInput &input, const Data &data);

// The wild Pokémon's flee test as the Great Marsh's menu opens (battle.md, The Great Marsh's battle): one
// draw, % 255 at most its species' flee rate × the flee byte's share; it sets `fleeing`. A battle's start
// calls it once after begin's draws; step calls it after each turn that does not end the battle, after the
// turn's closing pair.
[[nodiscard]] Result<void> marshFleeTest(BattleState &state, const Data &data);

// Whether `battler` may make `choice` as the turn begins: a usable slot whose move is played, aimed at a standing foe
// when the move takes one. step itself takes a fainted foe and retargets, as the game does mid-turn.
[[nodiscard]] Result<void> aimed(const BattleState &state, std::uint8_t battler, const Choice &choice, const Data &data);

// In a double battle, the fainted player battler that step left waiting (`replacing`) replaced by a party
// member (battle-doubles.md, Double battles: a replacement): the member takes its place and loses to Stealth
// Rock there, then the turn's closing pass and a sort; with
// the other down too and a member left, that one waits first (Both down). Refused: no battler waiting or another one, a member
// with no HP.
[[nodiscard]] Result<void> replace(BattleState &state, std::uint8_t battler, const Battler &member,
                                  const Data &data);

// The order the battle sorts battlers by speed (battle-doubles.md, Double battles: sorting by speed): from 0,
// 1, ..., every pair i < j in turn; the later goes first when it stands and the earlier has fainted, or else
// when it is faster, and an exact tie between two standing or two fainted battlers draws, the later first on
// an odd draw.
[[nodiscard]] std::array<std::uint8_t, 4> sortBySpeed(BattleState &state, HoldTable holds);

// A battle's start (battle.md, "The battle's start"): the generator from `seed`, then the four draws as the battle is set
// up and its opening, so the first turn's choice is the next draw.
[[nodiscard]] BattleState begin(Kind kind, const Battler &player, const Battler &enemy, std::uint32_t seed,
                                bool criticals, const Data &data);

// Sets a battle's generator from its seed, past the four draws as the battle is set up, which the first turn's order
// reads (BattleState::claw).
void seed(BattleState &state, std::uint32_t from);

// A battle's opening (battle-doubles.md, Double battles: the opening), with its battlers and generator set: a sort by
// speed, the ability pass, what each lead's ability does as it comes in, from the fastest, and a sort.
void openBattle(BattleState &state, const Data &data);

}  // namespace pt::sim::battle
