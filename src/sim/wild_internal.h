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
Result<void> seatBench(const State &state, battle::BattleState &b, const World &world);
void keep(battle::Battler &entry, const battle::Battler &out);
void markDex(DexBits &bits, std::uint16_t species);
void put(std::vector<std::uint8_t> &out, std::uint64_t v, int bytes);
std::uint32_t checksum(std::span<const std::uint8_t> bytes);
Result<void> startWild(State &next, const World &world, std::size_t fighter, std::uint16_t species,
                       std::uint8_t level, std::uint16_t zone, std::uint8_t behaviour,
                       std::optional<WildForm> form = std::nullopt);
Result<bool> meet(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour,
                  std::uint8_t hour, Draw how, std::optional<std::uint16_t> marshBalls = std::nullopt);
Result<void> beginDouble(State &state, const World &world, std::uint16_t number,
                         const formats::trainer::Trainer &trainer);
Result<void> beginTwoFoes(State &state, const World &world, const TrainerStart &start);
Result<battle::Turn> chooseMarsh(State &state, const World &world, const Choice &choice);
void giveBack(battle::Battler &entry, const battle::Battler &out);



}  // namespace pt::sim::wild
