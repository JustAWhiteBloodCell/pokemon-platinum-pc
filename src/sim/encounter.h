#pragma once

#include <cstdint>
#include <optional>

#include "formats/encounters.h"
#include "formats/meeting_days.h"
#include "rom/rom.h"
#include "sim/rng.h"

// Whether a step onto tall grass starts a wild battle, and with what (docs/re/encounters.md, "The rule").
namespace pt::sim {

struct WildEncounter {
	std::uint8_t slot = 0;  // 0-11 in the record's grass table
	std::uint16_t species = 0;
	std::uint8_t level = 0;
	bool operator==(const WildEncounter &) const = default;
};

// The general check of a step, in percent (encounters.md, The general check): 40, or 70 where `often` (deep grass, or
// on the bike), and the change of the day where `days` lists it; 1 to 100.
[[nodiscard]] std::uint32_t generalCheck(const formats::MeetingDays &days, std::uint8_t month, std::uint8_t day, bool often);

// The checks of one step onto grass: whether it meets anything, before what is drawn; as grassStep's, which makes them.
[[nodiscard]] bool grassGate(Lcg &field, std::uint8_t &steps, std::uint32_t rate, std::uint32_t general);

// The encounter draws of one step onto grass, from the field's generator, on the frame the player arrives. `steps` is
// the game's step counter (encounters.md, The rule): below 5 the first-steps gate draws too, and the step adds one up to 5. `hour`
// picks the time-of-day species. `general` is the second check's bound (generalCheck).
// With `swarm` (encounters.md, Swarms) slots 0 and 1 give the record's swarm species, at their own levels.
[[nodiscard]] rom::Result<std::optional<WildEncounter>> grassStep(Lcg &field, std::uint8_t &steps,
                                                                  const formats::EncounterRecord &record,
                                                                  std::uint8_t hour, std::uint32_t general,
                                                                  bool swarm = false);

// Sweet Scent's draw on grass (field-movement.md, From the party menu): the slot draw alone, with no gate or rate
// check, none when the record's grass rate is 0. `hour` and `swarm` as grassStep.
// The slot draw on a patch of the Poké Radar (encounters.md, The Poké Radar): as scentDraw, and on a patch of kind 1 four
// of the slots give the record's Radar species.
[[nodiscard]] rom::Result<std::optional<WildEncounter>> radarDraw(Lcg &field, const formats::EncounterRecord &record,
																  std::uint8_t hour, bool swarm, std::uint8_t kind);

[[nodiscard]] rom::Result<std::optional<WildEncounter>> scentDraw(Lcg &field, const formats::EncounterRecord &record,
																  std::uint8_t hour, bool swarm = false);

// The checks of one surfing step onto water, as waterStep's, which makes them.
[[nodiscard]] bool waterGate(Lcg &field, std::uint8_t &steps, std::uint32_t rate, std::uint32_t general);

// The encounter draws of one surfing step onto water (encounters.md, On water), from the field's generator: the steps
// gate (below 5) while `steps` is below 8 - rate / 10, which then adds one; below `general` (generalCheck); below the
// table's rate; then the slot and the level. None when the table's rate is 0.
[[nodiscard]] std::optional<WildEncounter> waterStep(Lcg &field, std::uint8_t &steps, const formats::WaterTable &table,
													 std::uint32_t general);

// Sweet Scent's draw on water: the slot and the level alone, none when the table's rate is 0.
[[nodiscard]] std::optional<WildEncounter> waterScent(Lcg &field, const formats::WaterTable &table);

}  // namespace pt::sim
