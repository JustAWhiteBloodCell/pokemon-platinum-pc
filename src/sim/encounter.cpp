#include "sim/encounter.h"

#include <algorithm>
#include <array>
#include <format>

namespace pt::sim {
namespace {

// A draw's bucket: its value / 656, 0-99 (encounters.md).
std::uint32_t bucket(std::uint16_t value) {
	return value / 656u;
}

// Bucket to grass slot: the first bucket of each slot 1-11 (weights 20, 20, 10, 10, 10, 10, 5, 5, 4, 4, 1, 1).
constexpr std::array<std::uint8_t, 11> slotStarts{20, 40, 50, 60, 70, 80, 85, 90, 94, 98, 99};

constexpr std::uint32_t firstStepsGate = 5;  // percent, while the step counter is below 5
// The general check, in percent (encounters.md, The general check).
constexpr std::int32_t kGeneral = 40, kMoreOften = 30, kGeneralAtMost = 100;

// The hours of the clock's periods for slots 2 and 3 (encounters.md, The hour): from 4 the record's own species,
// from 10 the day pair, from 20 the night pair, which holds until 4.
constexpr std::uint8_t kMorningFrom = 4, kDayFrom = 10, kNightFrom = 20, kHours = 24;

// The species slot 2 or 3 gives at `hour`.
std::uint16_t hourSpecies(const formats::EncounterRecord &record, std::uint8_t slot, std::uint8_t hour) {
	if (hour >= kMorningFrom && hour < kDayFrom) {
		return record.grass[slot].species;
	}
	return hour >= kDayFrom && hour < kNightFrom ? record.day[slot - 2] : record.night[slot - 2];
}

// The slot draw and the Pokémon it picks at `hour`, with today's swarm here or not.
WildEncounter slotOf(Lcg &field, const formats::EncounterRecord &record, std::uint8_t hour, bool swarm) {
	const std::uint32_t b = bucket(field.next());
	std::uint8_t slot = 0;
	while (slot < slotStarts.size() && b >= slotStarts[slot]) {
		++slot;
	}
	WildEncounter e{.slot = slot, .species = record.grass[slot].species, .level = record.grass[slot].level};
	if (slot == 2 || slot == 3) {
		e.species = hourSpecies(record, slot, hour);  // at the slot's own level
	} else if (swarm && slot < record.swarm.size()) {
		e.species = record.swarm[slot];
	}
	return e;
}

// Bucket to water slot: the first bucket of each slot 1-4 (weights 60, 30, 5, 4, 1).
constexpr std::array<std::uint8_t, 4> waterSlotStarts{60, 90, 95, 99};
constexpr std::uint32_t kGateSteps = 8, kGateRatePerStep = 10;  // the gate's end: 8 - rate / 10 steps

// The water slot draw, then the level draw: the slot's lowest level plus the draw modulo its range.
WildEncounter waterSlotOf(Lcg &field, const formats::WaterTable &table) {
	const std::uint32_t b = bucket(field.next());
	std::uint8_t slot = 0;
	while (slot < waterSlotStarts.size() && b >= waterSlotStarts[slot]) {
		++slot;
	}
	const formats::WaterSlot &s = table.slots[slot];
	const std::uint8_t low = std::min(s.minLevel, s.maxLevel), high = std::max(s.minLevel, s.maxLevel);
	const auto level = static_cast<std::uint8_t>(low + field.next() % (high - low + 1u));
	return {.slot = slot, .species = s.species, .level = level};
}

rom::Result<void> measured(std::uint8_t hour) {
	if (hour >= kHours) {
		return std::unexpected(rom::Error{std::format("encounter: no hour {}", hour)});
	}
	return {};
}

}  // namespace

std::uint32_t generalCheck(const formats::MeetingDays &days, std::uint8_t month, std::uint8_t day, bool often) {
	const auto listed = std::ranges::find_if(days, [&](const auto &d) { return d.month == month && d.day == day; });
	const std::int32_t change = listed == days.end() ? 0 : listed->change;
	return static_cast<std::uint32_t>(std::clamp(kGeneral + (often ? kMoreOften : 0) + change, 1, kGeneralAtMost));
}

rom::Result<std::optional<WildEncounter>> scentDraw(Lcg &field, const formats::EncounterRecord &record,
													std::uint8_t hour, bool swarm) {
	if (record.grassRate == 0) {
		return std::optional<WildEncounter>{};
	}
	if (auto ok = measured(hour); !ok) {
		return std::unexpected(ok.error());
	}
	return slotOf(field, record, hour, swarm);
}

rom::Result<std::optional<WildEncounter>> radarDraw(Lcg &field, const formats::EncounterRecord &record,
													std::uint8_t hour, bool swarm, std::uint8_t kind) {
	constexpr std::array<std::uint8_t, 4> kRadarSlots{4, 5, 10, 11};
	auto met = scentDraw(field, record, hour, swarm);
	if (met && *met && kind == 1) {
		const auto slot = std::ranges::find(kRadarSlots, (*met)->slot);
		if (slot != kRadarSlots.end()) {
			(*met)->species = record.radar[static_cast<std::size_t>(slot - kRadarSlots.begin())];
		}
	}
	return met;
}

bool grassGate(Lcg &field, std::uint8_t &steps, std::uint32_t rate, std::uint32_t general) {
	if (rate == 0) {
		return false;
	}
	const bool early = steps < 5;
	if (early) {
		steps += 1;
	}
	if (early && bucket(field.next()) >= firstStepsGate) {
		return false;
	}
	return bucket(field.next()) < general && bucket(field.next()) < rate;
}

rom::Result<std::optional<WildEncounter>> grassStep(Lcg &field, std::uint8_t &steps,
                                                    const formats::EncounterRecord &record, std::uint8_t hour,
                                                    std::uint32_t general, bool swarm) {
	if (record.grassRate == 0) {
		return std::optional<WildEncounter>{};
	}
	if (auto ok = measured(hour); !ok) {
		return std::unexpected(ok.error());
	}
	if (!grassGate(field, steps, record.grassRate, general)) {
		return std::optional<WildEncounter>{};
	}
	return slotOf(field, record, hour, swarm);
}

std::optional<WildEncounter> waterStep(Lcg &field, std::uint8_t &steps, const formats::WaterTable &table,
									   std::uint32_t general) {
	if (!waterGate(field, steps, table.rate, general)) {
		return std::nullopt;
	}
	return waterSlotOf(field, table);
}

bool waterGate(Lcg &field, std::uint8_t &steps, std::uint32_t rate, std::uint32_t general) {
	if (rate == 0) {
		return false;
	}
	// The steps gate holds while the counter is below 8 - rate / 10 (encounters.md, On water): 7 at rate 10.
	const std::uint32_t gateEnd = kGateSteps - std::min(kGateSteps, rate / kGateRatePerStep);
	const bool early = steps < gateEnd;
	if (early) {
		steps += 1;
	}
	if (early && bucket(field.next()) >= firstStepsGate) {
		return false;
	}
	return bucket(field.next()) < general && bucket(field.next()) < rate;
}

std::optional<WildEncounter> waterScent(Lcg &field, const formats::WaterTable &table) {
	if (table.rate == 0) {
		return std::nullopt;
	}
	return waterSlotOf(field, table);
}

}  // namespace pt::sim
