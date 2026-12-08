#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "rom/rom.h"
#include "sim/battle/constants.h"
#include "sim/rng.h"

// The battle state: battlers, the turn's inputs and outputs, and saving them (docs/design/battle-engine.md).
namespace pt::sim::battle {

using rom::Error;
using rom::Result;

enum Stage : std::uint8_t { Hp = 0, Attack, Defence, Speed, SpAttack, SpDefence, Accuracy, Evasion };

// The fields of a battler the turn reads and writes, as the game keeps them (battle.md, "Battlers").
struct Battler {
	std::uint16_t species = 0;
	std::array<std::uint8_t, 2> types{};
	std::uint8_t level = 1;
	std::uint16_t attack = 0, defence = 0, speed = 0, spAttack = 0, spDefence = 0;
	std::uint16_t hp = 0, maxHp = 0;
	std::array<std::uint16_t, 4> moves{};  // move ids, 0 for none
	std::array<std::uint8_t, 4> pp{};
	std::array<std::uint8_t, 8> stages{6, 6, 6, 6, 6, 6, 6, 6};  // indexed by Stage, 6 neutral
	std::uint32_t personality = 0;  // battler +0x68
	std::uint32_t ivs = 0;          // battler +0x14: HP, attack, defence, speed, special attack, special defence, 5 bits each
	std::uint16_t item = 0;         // held; a turn with one is refused
	std::uint8_t ability = 0;       // battler +0x27
	std::uint32_t status = 0;       // battler +0x6C: paralysed or the sleep counter; other conditions are refused
	std::uint32_t condition = 0;    // battler +0x70: the confusion counter and `curled`; other bits are refused. Not kept after
	                                // the battle or a switch
	std::uint32_t experience = 0;   // the party entry's total (battle.md, Experience); 0 for a foe
	std::array<std::uint8_t, 6> effort{};  // effort values, in the IVs' stat order
	std::uint32_t trainerId = 0;  // the original trainer's (saves.md, Party entry); 0 for a foe
	// The party entry's name in the game's character codes, 0xFFFF after the last (saves.md); all 0 for none, where
	// the species' name stands.
	std::array<std::uint16_t, 11> nickname{};
	bool operator==(const Battler &) const = default;
};

enum class Kind : std::uint8_t { Wild = 0, Trainer = 1 };

struct BattleState {
	Kind kind = Kind::Wild;
	std::array<Battler, 2> battlers{};  // 0 the player's, 1 the enemy's
	Lcg rng{};                          // the battle's own generator
	std::uint32_t aiFlags = 0;          // the trainer's (trainers.md); 0 for a wild battle
	// Whether a damaging move draws for a critical hit: bit 0 of the game's battle word +0x240C, clear. Set in the
	// first trainer battle, clear in the wild one; what sets it at a battle's start is not known (open-items.md, O38).
	bool criticals = true;
	std::uint32_t turns = 0;
	std::uint8_t escapes = 0;  // tries to run that reached the draw (battle.md, Running)
	// The enemy trainer's members that could come in, the one out not counted, in party order: the switch-out test
	// reads them (battle.md, The trainer's switch-out test).
	std::uint8_t reserves = 0;
	std::array<Battler, 5> reserve{};
	std::array<std::uint8_t, 5> reserveMember{};  // each one's place in the trainer's party
	std::uint8_t enemyMember = 0;                 // the place of the one out
	// The player's last move used on the enemy, hit or missed, 0 after a new enemy comes in; unknown after the
	// player's switch, where what the game keeps is not measured.
	std::uint16_t lastMove = 0;
	bool lastMoveUnknown = false;
	bool over = false;  // a battler fainted or the player ran; after a faint the game's draws are not known
	bool ran = false;
	bool caught = false;  // the player's ball caught the wild Pokémon; `over` is set too
	std::array<std::uint16_t, 2> stored{};  // the damage each battler took while it bides (battle.md, Bide)
	std::array<std::uint8_t, 2> chant{};     // Lucky Chant's turns left on each side (battle.md, Lucky Chant)
	std::array<std::uint8_t, 2> locked{};    // Lock-On's turns left on each battler, by the other (battle.md, Lock-On)
	bool operator==(const BattleState &) const = default;
};

// What the player chose, and optionally what the enemy must do this turn (force_enemy, as the harness's): the AI
// still chooses, drawing as it would, and the forced slot replaces its choice.
struct TurnInput {
	std::uint8_t playerSlot = 0;
	std::optional<std::uint8_t> enemySlot{};
	bool run = false;  // in place of a move
	std::optional<Battler> switchTo{};  // in place of a move: the party's Pokémon to send in (wild battles)
	std::optional<std::uint16_t> ball{};  // in place of a move: the ball's item thrown (wild battles)
	// In place of a move: an item, with the HP it restores to the fighter as it is chosen (0 for an item used on
	// another member)
	std::optional<std::uint16_t> heal{};
};

// One move as it was played, in order.
struct Action {
	std::uint8_t battler = 0, slot = 0;
	std::uint16_t move = 0;
	bool critical = false, hit = false;
	std::uint16_t damage = 0;
	bool paralysedTarget = false;  // the move's chance paralysed the target
	bool confusedTarget = false;   // the move confused the target
	std::uint16_t drained = 0;     // HP the user regained (battle.md, Drain)
	bool statusTarget = false;     // the target fell asleep, was paralysed by a status move, burned or poisoned
	bool lowered = false;          // the move's chance lowered one of the target's stages
	std::uint8_t strikes = 0;      // the strikes that landed, for a multi-hit move
	std::uint16_t recoiled = 0;    // HP the user lost to recoil (battle.md, Recoil)
	bool operator==(const Action &) const = default;
};

// What beating `foe` gave `winner`: experience and the levels it rose to, with the moves learnt on the way.
struct Gain {
	std::uint32_t experience = 0;
	std::uint8_t levels = 0;
	std::vector<std::uint16_t> learnt;
	bool operator==(const Gain &) const = default;
};

struct Turn {
	std::uint8_t enemyChoice = 0;  // the AI's slot, before any force
	std::vector<Action> actions;  // the moves used, in order; a battler fully paralysed has none
	std::array<bool, 2> fullyParalysed{};  // by side (battle.md, Paralysis)
	std::array<bool, 2> hurtItself{};      // by side, in its confusion (battle.md, Confusion)
	std::array<bool, 2> slept{};           // by side: asleep as its move came (battle.md, Sleep)
	std::array<bool, 2> frozen{};          // by side: frozen as its move came (battle.md, Freeze)
	std::array<bool, 2> flinched{};        // by side: a flinch chance passed against it this turn (battle.md, Flinching)
	std::array<std::uint16_t, 2> residual{};  // by side: HP lost to poison or a burn at the turn's end
	std::array<std::uint16_t, 2> squeezed{};  // by side: HP lost to a trap at the turn's end
	std::optional<Gain> gain{};  // set by sim::wild when the player's side wins: the fighter's
	struct MemberGain {
		std::uint8_t member = 0;  // of the party
		Gain gain;
	};
	std::vector<MemberGain> gains{};
	std::uint32_t moneyLost = 0;  // set by sim::wild when the player loses (battle.md, Losing)
	std::optional<std::uint8_t> enemySwitched{};  // the trainer's member it switched to, by party place
	std::uint32_t prize = 0;      // set by sim::wild when the player beats a trainer (battle.md, Prize money)
	// A ball thrown: its item, and the shakes that passed, 0-4; four, or a Master Ball, catch.
	struct Throw {
		std::uint16_t ball = 0;
		std::uint8_t shakes = 0;
		bool caught = false;
		bool operator==(const Throw &) const = default;
	};
	std::optional<Throw> thrown{};
	std::optional<std::uint16_t> healed{};  // the HP an item gave the fighter, when the turn's action was one
};

// One battler as bytes, as the battle state keeps it, for a party kept beside a battle; no version or checksum of its
// own. loadBattler reads at `at` and moves it past.
inline constexpr std::size_t battlerBytes = 2 + 2 + 1 + 10 + 4 + 8 + 4 + 8 + 4 + 4 + 2 + 1 + 4 + 4 + 4 + 6 + 4 + 22;

void saveBattler(std::vector<std::uint8_t> &out, const Battler &battler);

[[nodiscard]] Result<Battler> loadBattler(std::span<const std::uint8_t> bytes, std::size_t &at);

// Versioned and checksummed; another version, or a damaged state, is refused whole.
[[nodiscard]] std::vector<std::uint8_t> save(const BattleState &state);

[[nodiscard]] Result<BattleState> load(std::span<const std::uint8_t> bytes);

}  // namespace pt::sim::battle
