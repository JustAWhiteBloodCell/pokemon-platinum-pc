#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

#include "frontier/engine.h"
#include "frontier/state.h"
#include "script/runner.h"
#include "script/tower.h"

// What the Battle Factory, Castle and Arcade draw alike (frontier-factory.md, A new set; frontier-castle.md, A new
// set; frontier-arcade.md, A new set): the field generator's draws, a set's 14 trainers, a member built from a set,
// a trainer's team of three, and the copies of the party's members.
namespace pt::frontier {

// The facilities' trainers' lines: bank 614, three for each trainer, its opening line first.
inline constexpr std::uint16_t kTrainerLines = 614, kLinesPerTrainer = 3;

// The foe trainer's AI flags in the Factory, Castle and Arcade (frontier-scripts.md, The Frontier's battles): by the
// sets cleared, or every flag for a leader.
std::uint32_t facilityAi(std::uint16_t setsCleared, bool leader);

// The opening line of foe trainer `k` of the battle (0, or 1 for a partner's) in the box; the script yields once and
// waits for the printer itself. Refused: a trainer past the set.
Result<Flow> showFoeLine(Machine &m, std::span<const std::uint16_t> trainers, std::uint8_t battle, std::uint8_t k);

// One draw of the field generator: its high half (docs/re/rng.md).
std::uint16_t fieldDraw(std::uint32_t &seed);

// A facility's leader, by battle number 7 × sets cleared + position + 1, in the modes below
// `FacilityRule::leaderModes`.
struct Leader {
	unsigned number;
	std::uint16_t trainer;
};
struct FacilityRule {
	std::span<const Leader> leaders;
	std::uint8_t leaderModes;
};

// The set's 14 trainers, one draw each from the round's range (sets cleared, at most 7), drawn again when equal to
// an earlier one; the leader's places take no draw.
void drawTrainers(std::span<std::uint16_t> trainers, const FacilityRule &rule, std::uint8_t mode,
				  std::uint16_t setsCleared, std::uint32_t &seed);

// The field generator's state for command `m`, kept in the field's script state from the first draw; it needs the
// Frontier's sets too.
Result<std::uint32_t *> fieldSeedOf(Machine &m);

// The member built from set `s` at `ivs`: its own trainer id (two draws, low half first), then
// script::facilityMember.
script::TowerFoeMon facilityMember(std::uint16_t s, std::uint8_t ivs, std::uint32_t &seed,
								   const script::Input::FacilitySets &data);

// A trainer's team's IVs, by the trainer's index (frontier-castle.md, A new set).
std::uint8_t facilityIvs(std::uint16_t trainer);

// The team of trainer `trainer` into `foes` (set ids) and `mons`, one member for each (frontier-castle.md, A new
// set): draws over the trainer's list, a set drawn again while its species or item is an earlier pick's, up to 50
// times; then their members.
Result<void> drawFacilityTeam(std::uint16_t trainer, std::span<std::uint16_t> foes,
							  std::span<script::TowerFoeMon> mons, std::uint32_t &seed,
							  const script::Input::FacilitySets &data);

// The copies of the party's `slots` (Input::facilityParty) into `out`, with no held items (frontier-castle.md, The
// party's copies). Refused: no party given, a slot past the party, or an egg; `who` names the command.
Result<void> copyFacilityParty(std::span<script::FacilityMember> out, std::span<const std::uint8_t> slots,
							   const script::Input &in, std::string_view who);

}  // namespace pt::frontier
