#pragma once

// Eggs in the field (field-movement.md, Egg cycles): the walking steps that count their cycles down, and the hatch
// command 428 makes (script-commands/400-499.md, Command 428). Also what walking does for the party's friendship
// (field-movement.md, Friendship by walking).

#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "sim/battle/state.h"
#include "sim/wild.h"

namespace pt::sim::eggs {

// A cycle every kCycleSteps walking steps (tools/harness/field_eggs.py, `confirmed`): each egg's counter (its
// friendship) loses 1, or kHastened with a member that is not an egg whose ability is one of kHasteners (49
// `confirmed` by the same harness; 40 `likely`, the explainer's reading).
inline constexpr std::uint8_t kCycleSteps = 255;
inline constexpr std::uint8_t kHastened = 2;
inline constexpr std::array<std::uint8_t, 2> kHasteners{40, 49};
// What a cycle that finds an egg's counter at 0 starts (the explainer's reading): common script 2031, which runs 428,
// after counting game record 0xB and score event 0xF.
inline constexpr std::uint16_t kHatchScript = 2031;
inline constexpr std::size_t kHatchRecord = 0xB;
inline constexpr std::uint16_t kHatchScore = 0xF;
// A hatched Pokémon's friendship (tools/harness/script_hatch.py, `confirmed`).
inline constexpr std::uint8_t kHatchedFriendship = 120;

// One walking step: `steps` counts it, and on a cycle each egg in party order loses its amount, down to 0. True when
// the cycle meets an egg whose counter is already 0, which stops the cycle there: its hatch script starts.
[[nodiscard]] bool step(std::span<battle::Battler> party, std::uint8_t &steps);

// The first egg whose counter is 0, which 428 hatches.
[[nodiscard]] std::optional<std::size_t> ready(std::span<const battle::Battler> party);

// The egg hatched: no longer an egg, its friendship kHatchedFriendship and its name the species' (no nickname); the
// Pokédex has its species seen and caught (the explainer's reading; tools/harness/field_eggs.py).
void hatch(battle::Battler &egg, wild::DexBits &caught, wild::DexBits &seen);

// Friendship by walking (tools/harness/field_friendship.py, `confirmed`): every kFriendshipSteps steps each member, in
// party order, draws once from the field's generator, an egg and a fainted one too. An even draw gives a member that
// is no egg kWalkFriendship, with raised()'s bonuses at `place` (a zone's, wild::World::zonePlaces), then half as much
// again for a held item of effect kSootheBell in `holds` (battle::Data::holds).
inline constexpr std::uint16_t kFriendshipSteps = 128;
inline constexpr std::array<int, 3> kWalkFriendship{1, 1, 1};
inline constexpr std::uint8_t kSootheBell = 0x35;
void befriend(wild::State &state, std::uint8_t place, std::span<const std::array<std::uint8_t, 2>> holds);

}  // namespace pt::sim::eggs
