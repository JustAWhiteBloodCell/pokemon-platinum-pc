#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string_view>

#include "script/runner.h"
#include "script/tower.h"

// A Battle Tower team as the game builds it for a foe (the Frontier's 132 0x28) and for a partner candidate (477 56):
// frontier-scripts.md, The Battle Tower's 132; script-commands/400-499.md, Command 477.
namespace pt::script {

// Trainer `trainer`'s team of `size`, drawn with the Tower's generator `random` (tools/harness/frontier_tower_team.py
// and script_tower_partners.py). Sets are drawn from the trainer's list until the team is full: a species already
// taken (`takenSpecies` too) draws again, and so does a held item already taken (`takenItems` too, none never) until
// 50 such; past that every member holds the slot's replacement item. Then two draws give the team's trainer id, and
// two a try each member's personality, until its nature is the set's and it is not shiny. IVs go by the trainer,
// effort values split 510 over the set's flagged stats (at most 255 each), and a member knowing Frustration has
// friendship 0. `who` names the asker in a failure.
// One member from `set`, as the Frontier builds every facility's (frontier-common's builder): the trainer id given,
// two draws a try for the personality until its nature is the set's and it is not shiny, all IVs `ivs`, effort
// values split 510 over the set's flagged stats (at most 255 each), friendship 0 when it knows Frustration.
TowerFoeMon facilityMember(const formats::frontier::FacilitySet &set, std::uint32_t trainerId, std::uint8_t ivs,
						   const std::function<std::uint16_t()> &draw);

Result<TowerFoe> buildTowerTeam(std::uint32_t &random, const Input::FacilitySets &data, std::uint16_t trainer,
								std::uint8_t size, std::span<const std::uint16_t> takenSpecies,
								std::span<const std::uint16_t> takenItems, std::string_view who);

}  // namespace pt::script
