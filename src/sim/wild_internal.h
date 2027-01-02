#pragma once

// The wild and trainer battles' own parts, shared by wild*.cpp and by nothing else (wild.h is the interface).

#include <array>
#include <cstdint>

#include "sim/wild.h"

namespace pt::sim::wild {


enum class Draw : std::uint8_t { Step, Scent, Mud };

constexpr std::size_t partyLimit = 6;

// The parts the files share (each is described where it is defined).
void setReserves(battle::BattleState &b, std::span<const battle::Battler> party);
std::optional<std::uint8_t> lead(const State &state);
Result<battle::Battler> fighterOf(const battle::Battler &member, const World &world);
Result<void> seatBench(const State &state, battle::BattleState &b, const World &world, std::span<const std::uint8_t> out);
// `back`: its item was knocked off, so the party's entry has it still (battle-moves-3.md, Knock Off).
void keep(battle::Battler &entry, const battle::Battler &out, bool back);
// Whether the item of the player's party member `member` was knocked off in the battle.
[[nodiscard]] bool knocked(const battle::BattleState &battle, std::size_t member);
// A party member as the battle going on takes it in: with no item, once that was knocked off.
Result<battle::Battler> joining(const State &state, const battle::BattleState &battle, std::size_t member, const World &world);
void markDex(DexBits &bits, std::uint16_t species);
bool dexHas(const DexBits &bits, std::uint16_t species);
// What medicine used in the battle does (battle_medicine.h): the member's entry after it, the battle after it when the
// member is the fighter, and the HP it gained. Refused: an item not played, or one that would have no effect.
struct Treatment {
	battle::Battler member;
	std::optional<battle::BattleState> battle;
	std::uint16_t hp = 0;
	std::uint8_t battler = battle::kNoBattler;  // the member's, or none while it is on the bench
};
Result<Treatment> treat(const State &state, const World &world, const Choice &choice);
void put(std::vector<std::uint8_t> &out, std::uint64_t v, int bytes);
std::uint32_t checksum(std::span<const std::uint8_t> bytes);
Result<void> engage(State &next, const World &world, std::size_t fighter, const battle::Battler &enemy,
                    std::uint16_t zone, std::uint8_t behaviour);
void radarAfter(State &next);
Result<void> startWild(State &next, const World &world, std::size_t fighter, std::uint16_t species,
                       std::uint8_t level, std::uint16_t zone, std::uint8_t behaviour,
                       std::optional<WildForm> form = std::nullopt);
Result<bool> meet(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour,
                  const When &when, Draw how, std::optional<std::uint16_t> marshBalls = std::nullopt);
Result<void> beginDouble(State &state, const World &world, std::uint16_t number,
                         const formats::trainer::Trainer &trainer);
Result<void> beginTwoFoes(State &state, const World &world, const TrainerStart &start);
Result<battle::Turn> chooseMarsh(State &state, const World &world, const Choice &choice);
void giveBack(battle::Battler &entry, const battle::Battler &out, bool back);
void asksFor(State &state, std::uint8_t member, const battle::Gain &gain);



}  // namespace pt::sim::wild
