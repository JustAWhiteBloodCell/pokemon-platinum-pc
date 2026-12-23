#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "frontier/engine.h"
#include "frontier/state.h"
#include "script/runner.h"
#include "script/tower.h"

// What the Battle Factory and the Battle Castle draw alike (frontier-factory.md, A new set; frontier-castle.md, A new
// set): the field generator's draws, a set's 14 trainers and a member built from a set.
namespace pt::frontier {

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

}  // namespace pt::frontier
