#include "sim/encounter.h"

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
constexpr std::uint32_t firstRateCheck = 30;  // percent; not the record's rate (encounters.md: where it comes from is open)

// The slot draw and the Pokémon it picks, at 12:00.
WildEncounter slotOf(Lcg &field, const formats::EncounterRecord &record) {
	const std::uint32_t b = bucket(field.next());
	std::uint8_t slot = 0;
	while (slot < slotStarts.size() && b >= slotStarts[slot]) {
		++slot;
	}
	WildEncounter e{.slot = slot, .species = record.grass[slot].species, .level = record.grass[slot].level};
	if (slot == 2 || slot == 3) {
		e.species = record.day[slot - 2];  // at 12:00 the day species, at the slot's own level
	}
	return e;
}

rom::Result<void> measured(std::uint8_t hour) {
	if (hour != 12) {
		return std::unexpected(rom::Error{std::format("encounter: the species at hour {} are not measured", hour)});
	}
	return {};
}

}  // namespace

rom::Result<std::optional<WildEncounter>> scentDraw(Lcg &field, const formats::EncounterRecord &record,
													std::uint8_t hour) {
	if (record.grassRate == 0) {
		return std::optional<WildEncounter>{};
	}
	if (auto ok = measured(hour); !ok) {
		return std::unexpected(ok.error());
	}
	return slotOf(field, record);
}

rom::Result<std::optional<WildEncounter>> grassStep(Lcg &field, std::uint8_t &steps,
                                                    const formats::EncounterRecord &record, std::uint8_t hour) {
	if (record.grassRate == 0) {
		return std::optional<WildEncounter>{};
	}
	if (auto ok = measured(hour); !ok) {
		return std::unexpected(ok.error());
	}
	const bool early = steps < 5;
	if (early) {
		steps += 1;
	}
	if (early && bucket(field.next()) >= firstStepsGate) {
		return std::optional<WildEncounter>{};
	}
	if (bucket(field.next()) >= firstRateCheck || bucket(field.next()) >= record.grassRate) {
		return std::optional<WildEncounter>{};
	}
	return slotOf(field, record);
}

}  // namespace pt::sim
