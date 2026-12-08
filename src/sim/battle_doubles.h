#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "sim/battle.h"

// A double battle against a trainer, two Pokémon a side, turn by turn (docs/re/battle.md, Double battles). Battlers 0
// and 2 are the player's, 1 and 3 the trainer's; the battler opposite b is b XOR 1. Only what the harness has shown is
// played: plain damage to one foe and the Attack and Defence drops that hit both, no switches or items.
// Anything else is refused with an error that names it.
namespace pt::sim::battle::doubles {

struct DoubleState {
	std::array<Battler, 4> battlers{};
	Lcg rng{};
	std::uint32_t aiFlags = 0;  // the trainer's; the double battle adds flag 7 as it chooses
	bool criticals = true;      // as BattleState's
	std::uint32_t playerId = 0;  // the player's trainer id: a member with another's gains the traded bonus
	std::uint32_t turns = 0;
	bool over = false;  // one side has no battler standing
	std::uint8_t reserves = 0;   // the player's members able to come in for a fainted battler
	std::uint8_t replacing = 4;  // the fainted player battler waiting for a member (replace), 4 for none
	// By battler: who holds it with Wrap or Bind, 4 for none; the hold ends when that battler faints or is replaced
	// (battle.md, Wrap and Bind).
	std::array<std::uint8_t, 4> trapper{4, 4, 4, 4};
	// By battler, while it bides: the damage taken, and the last battler that dealt it, 4 for none (battle.md, Bide).
	std::array<std::uint16_t, 4> stored{};
	std::array<std::uint8_t, 4> struckBy{4, 4, 4, 4};
	std::array<std::uint8_t, 2> chant{};  // Lucky Chant's turns left on the player's side and the trainer's
	// By battler: Lock-On's turns left on it, and the battler whose lock it is, 4 for none (battle.md, Lock-On).
	std::array<std::uint8_t, 4> locked{};
	std::array<std::uint8_t, 4> lockedBy{4, 4, 4, 4};
	bool operator==(const DoubleState &) const = default;
};

// A battler's choice: its move slot and the battler it aims at. A move that hits both foes ignores the target.
struct Choice {
	std::uint8_t slot = 0;
	std::uint8_t target = 1;
	bool operator==(const Choice &) const = default;
};

struct TurnInput {
	std::array<Choice, 2> player{};  // battlers 0 and 2; a fainted battler's is ignored
};

// One move as it was played, in order: one per target it reached.
struct Action {
	std::uint8_t battler = 0, slot = 0, target = 0;
	std::uint16_t move = 0;
	bool critical = false, hit = false;
	std::uint16_t damage = 0;
	bool paralysedTarget = false;  // the move's chance paralysed the target
	bool confusedTarget = false;   // the move's chance confused the target
	std::uint16_t drained = 0;     // HP the user regained (battle.md, Drain)
	bool statusTarget = false;     // the move's chance burned or poisoned the target
	bool lowered = false;          // the move's chance lowered one of the target's stages
	bool inflicted = false;        // a status move put the target to sleep, paralysed or confused it
	std::uint8_t strikes = 0;      // the strikes that landed, for a multi-hit move
	bool operator==(const Action &) const = default;
};

struct Turn {
	std::array<Choice, 2> enemy{};  // battlers 1 and 3, as the AI chose; a fainted battler's is left at its default
	std::vector<Action> actions;
	std::array<bool, 4> fullyParalysed{};  // by battler; such a battler has no action (battle.md, Paralysis)
	std::array<bool, 4> hurtItself{};      // by battler, in its confusion; no action either (battle.md, Confusion)
	std::array<bool, 4> flinched{};        // by battler: a flinch chance passed against it (battle.md, Flinching)
	std::array<bool, 4> slept{};           // by battler: asleep through its move (battle.md, Sleep)
	std::array<bool, 4> frozen{};          // by battler: frozen through its move (battle.md, Freeze)
	std::array<std::uint16_t, 4> residual{};  // by battler: HP lost to poison or a burn at the turn's end
	std::array<std::uint16_t, 4> squeezed{};  // by battler: HP lost to a trap at the turn's end
	struct Gained {
		std::uint8_t battler = 0;  // 0 or 2
		Gain gain;
	};
	std::vector<Gained> gains;  // in the order the foes fell, then battler order
};

// Whether a double battle plays `move` (battle.md, Double battles: the engine): damage at one chosen foe, or a
// stat-stage move at the user, one foe or both. Refused with the reason, for a menu to show.
[[nodiscard]] Result<void> played(std::uint16_t move, const Data &data);

// Whether `battler` may make `choice` as the turn begins: a usable slot whose move is played, aimed at a standing foe
// when the move takes one. step itself takes a fainted foe and retargets, as the game does mid-turn.
[[nodiscard]] Result<void> aimed(const DoubleState &state, std::uint8_t battler, const Choice &choice, const Data &data);

// The enemy battler's choice, drawing as the game does (battle.md, Double battles: the AI): the foe pick, four values,
// then for each other standing battler four values and its slots' scores (scoreMoves, flag 7 added), and a tie-break
// among its best; then a tie-break among the foes with the highest best score. The ally is not a target: with the moves
// played, its score never reaches the foes'.
[[nodiscard]] Result<Choice> chooseEnemy(DoubleState &state, std::uint8_t battler, const Data &data);

// One turn: both enemies' choices, the turn order by priority and speed with a draw for each exact tie, the turn's
// opening draws, each standing battler's move, and the closing draws. With a player battler down and `reserves` left,
// the turn stops after two more sorts with that battler `replacing`, and replace plays the rest. When a foe faints,
// each standing player battler gets its share of the experience at once (battle::gain, shared between them), so a
// level-up changes the moves after it. Refused: a move effect not played, a held item, an aim at the
// ally, three battlers down, a move with no effect on its target, a replacement waiting, both player battlers down with
// a reserve left, and what battle::gain refuses. A refused turn changes nothing.
[[nodiscard]] Result<Turn> step(DoubleState &state, const TurnInput &input, const Data &data);

// The fainted player battler that step left waiting (`replacing`) replaced by a party member (battle.md, Double
// battles: a replacement): the member takes its place, then the turn's closing pass and a sort. Refused: no battler
// waiting or another one, a member with no HP.
[[nodiscard]] Result<void> replace(DoubleState &state, std::uint8_t battler, const Battler &member);

// The order the battle sorts battlers by speed (battle.md, Double battles: turn order): from 0, 1, 2, 3, every pair i < j
// in turn; the later goes first when it stands and the earlier has fainted, or else when it is faster, and an exact
// tie between two standing or two fainted battlers draws, the later first on an odd draw.
[[nodiscard]] std::array<std::uint8_t, 4> sortBySpeed(DoubleState &state);
// The draws of one pass of 0x0225B88F: one for each standing battler whose opposite battler stands.
[[nodiscard]] std::uint8_t passDraws(const DoubleState &state);

// Versioned and checksummed; another version, or a damaged state, is refused whole.
[[nodiscard]] std::vector<std::uint8_t> save(const DoubleState &state);
[[nodiscard]] Result<DoubleState> load(std::span<const std::uint8_t> bytes);

}  // namespace pt::sim::battle::doubles
