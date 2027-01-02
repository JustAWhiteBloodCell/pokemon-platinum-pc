#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "sim/battle/effects.h"

// The enemy's choices (battle.md, The enemy's choice).
namespace pt::sim::battle {

// Which of `party` a trainer sends in after `fainted` faints in a single battle, against `opponent` (battle.md, The
// trainer's next Pokémon); members at 0 HP are passed over. No draw. Refused: no member able to fight, a move the data
// does not have, and what the damage estimate does not play (held items and the abilities that change it).
[[nodiscard]] Result<std::size_t> nextMember(std::span<const Battler> party, const Battler &fainted,
                                             const Battler &opponent, const Data &data);

// The enemy's choice of slot, drawing from the battle's generator as the game does (battle.md, "The enemy's choice").
[[nodiscard]] Result<std::uint8_t> chooseEnemy(BattleState &state, const Data &data);
[[nodiscard]] Result<std::uint8_t> wildSlot(BattleState &state, std::uint8_t battler, const Data &data);

// The trainer AI's score of each of `self`'s slots against `target` (battle.md, The enemy's choice): 100 for a move,
// -1 for an empty slot, then each set flag of `flags`, lowest first, drawing the chance draws as it goes. Neither the
// four values before nor the tie-break after are drawn here. In a double battle `partner` is self's ally: flag 7's
// strongest move must beat its moves too, and `targetPartner` is the target's ally, whose HP flag 7 reads. Refused: a
// move without PP, an effect or flag not measured. `turn` is the battle's turn, 0 for the first (flag 3 reads it).
// `lasting`: the lasting effects flag 0 reads.
struct Lasting {
	bool chanting = false;      // Lucky Chant is on self's side
	bool targetLocked = false;  // anyone's Lock-On is on the target
	bool foreseeing = false;    // a Future Sight is due on either side
	// The speeds the last turn-order compare stored for self, the target and self's partner: Gyro Ball's power reads
	// them (battle-moves.md, Gyro Ball).
	std::uint32_t selfSpeed = 0, targetSpeed = 0, partnerSpeed = 0;
	// Self's partner after it fainted: flag 7's strongest move still counts its moves (battle-doubles.md,
	// Double battles: the AI).
	const Battler *fallenPartner = nullptr;
	bool settled = false;  // self came in before this turn: Fake Out fails (battle-moves-2.md, Fake Out)
	// The turns since the target came in: flag 2's Roar reads it (battle-moves.md, Roar and Whirlwind).
	std::uint32_t targetTurnsIn = 0, selfTurnsIn = 0;
	// The Sports' marks some battler carries: Electric or Fire estimates are halved (battle-moves.md, Mud
	// Sport; Water Sport).
	std::uint32_t sports = 0;
	// Reflect and Light Screen (kReflect, kLightScreen) are on self's side (battle-moves.md, Reflect and
	// Light Screen).
	std::array<bool, 2> screened{};
	Screens targetScreens{};  // what the target's side's screens make of a physical and a special estimate
	bool gravity = false;     // Gravity's turns run (battle-moves.md, Gravity)
	// Safeguard is on self's side, and on the target's (battle-moves.md, Safeguard).
	bool guarded = false, targetGuarded = false;
	bool misted = false;  // Mist is on self's side (battle-moves.md, Mist)
	// Tailwind blows on self's side, and on the target's (battle-moves.md, Tailwind).
	std::array<bool, 2> winds{};
	Weather weather = Weather::None;  // the weather up, Cloud Nine or not (battle-moves.md, Sandstorm)
	Weather acting = Weather::None;   // the weather that holds, which the estimates read (weatherAt)
	// Stealth Rock's rocks lie on the target's side (battle-moves.md, Stealth Rock)
	bool targetRocks = false;
	// Toxic Spikes' layers on the target's side (battle-moves.md, Toxic Spikes)
	std::uint8_t targetSpikes = 0;
	std::uint8_t targetPlainSpikes = 0;  // Spikes' (battle-moves-4.md, Spikes)
	bool taunted = false;  // self is taunted: its moves of power 0 are barred (battle-moves.md, Taunt)
	std::uint16_t disabled = 0;  // the move Disable bars for self, 0 for none (battle-moves.md, Disable)
	bool targetEncored = false;  // Encore's count on the target is not 0 (battle-moves.md, Encore)
	bool targetDisabled = false;  // Disable's count on the target is not 0 (battle-moves.md, Disable)
	bool targetTaunted = false;   // Taunt's count on the target is not 0 (battle-moves.md, Counter)
	std::uint16_t targetLast = 0;  // the move the target last used, 0 for none (battle-moves.md, Counter)
	std::uint16_t selfUsed = 0;     // the move self last used, 0 for none (battle-moves.md, Mimic; Spite)
	std::uint16_t chosen = 0;       // the move its Choice item holds self to (BattleState::chosen)
	std::uint8_t selfProtects = 0;  // self's Protect uses in a row (battle-moves.md, Protect and Detect)
	std::uint8_t targetProtects = 0;  // the target's Protect uses in a row (the same)
	std::array<std::uint16_t, 4> targetSeen{};  // the moves the AI has seen the target use (battle.md, The AI's seen moves)
	std::uint8_t targetShown = 0;  // the ability it has been shown, 0 for none (battle.md, The AI's memory of an ability)
	std::uint8_t targetPartnerShown = 0;  // the same of the target's partner in a double battle
	// no battler has used a move yet, so Copycat has none (battle-moves.md, Copycat)
	bool nothingUsed = false;
	std::uint8_t stockpile = 0;  // self's Stockpile count (battle-moves.md, Stockpile, Spit Up and Swallow)
	std::uint16_t usedItem = 0;  // the held item self used up, for Recycle (battle-moves.md, Recycle)
	std::size_t usedMoves = 0;  // the moves self has used, for Last Resort (battle-moves.md, Last Resort)
	// Each side's party members that could come in, self's and the target's (battle-moves.md, Self-Destruct).
	std::uint8_t selfReserves = 0, targetReserves = 0;
	// Self's members able to come in, in a single battle: flag 2's U-turn compares their estimates (battle-moves.md,
	// U-turn).
	std::span<const Battler> selfBench;
	// Whether a member of self's party has fallen (battle-moves-4.md, Healing Wish).
	bool selfFallen = false;
};
// Whether flag 0's guess of a two-ability target's ability is walked for a move of `effect` (battle.md, The AI's
// ability guess); the AI refuses the guess for any other.
[[nodiscard]] bool abilityGuessWalked(std::uint16_t effect);
[[nodiscard]] Result<std::array<int, 4>> scoreMoves(Lcg &rng, const Battler &self, const Battler &target,
                                                    std::uint32_t flags, std::uint32_t turn, const Data &data,
                                                    const Battler *partner = nullptr,
                                                    const Battler *targetPartner = nullptr, Lasting lasting = {});

// The trainer's choice in a single battle (battle.md, The enemy's choice), after its switch-out test. When the test
// decides a switch, the reserve goes to `switchTo` and no move is chosen; without `switchTo` it is refused.
[[nodiscard]] Result<std::uint8_t> chooseTrainer(BattleState &state, const Data &data,
                                                 std::optional<std::size_t> *switchTo,
                                                 std::optional<std::uint16_t> *itemUsed = nullptr);

// The last part of it: the move, with no switch-out test and no item.
[[nodiscard]] Result<std::uint8_t> trainerMove(BattleState &state, const Data &data);
// The bag item the trainer of `battler` (1, or 3 against two trainers) uses this turn (battle.md, The trainer's items),
// with no switch: slot k past the first is looked at only once its party's living count is at most its items at the
// start - k + 1; each slot whose test passes is spent, the last of them used. No draws.
[[nodiscard]] Result<std::optional<std::uint16_t>> trainerItem(BattleState &state, const Data &data,
                                                               std::uint8_t battler = 1);

// Whether the trainer's bag item is played: an HP item, a cure, the Full Restore or an X item; not Guard Spec.
[[nodiscard]] bool trainerItemPlayed(std::uint16_t item, const Data &data);

// The item's use on `b`: the HP it heals, the statuses it cures, or the stages it raises.
[[nodiscard]] Result<void> useItem(Battler &b, std::uint16_t item, const Data &data);
// What `item` changed of battler `b`, who was `before` it and is `after` it; its side's Mist is the caller's to add.
[[nodiscard]] Turn::Aid aidOf(std::uint8_t b, const Battler &before, const Battler &after, std::uint16_t item, const Data &data);

// A double battle's enemy battler `battler`, drawing as the game does (battle-doubles.md, Double battles: the
// AI): the foe pick, four values, then for each other standing battler four values and its slots' scores
// (scoreMoves, flag 7 added), and a tie-break among its best; then a tie-break among the foes, and the ally
// with a best of 100 or more, with the highest best score. Only Helping Hand and Acupressure bring the ally's
// best that high (battle.md: Helping Hand; Acupressure).
[[nodiscard]] Result<Choice> chooseEnemy(BattleState &state, std::uint8_t battler, const Data &data);

// A multi battle foe's or partner's switch-out check before its choice (battle-doubles.md, Multi battles: the
// switch-out check), with its draws: the reserve that comes in for it, none while it stays in.
[[nodiscard]] Result<std::optional<std::size_t>> multiSwitchCheck(BattleState &state, std::uint8_t battler, const Data &data);

}  // namespace pt::sim::battle
