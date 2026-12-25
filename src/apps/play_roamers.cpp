// The roaming Pokémon in play (docs/re/encounters.md, Roaming Pokémon): 540's starts, the zones the player comes into,
// and their records in the save.

#include <cstdlib>
#include <format>
#include <utility>

#include "apps/play_parts.h"
#include "sim/roamers.h"

namespace pt::apps::parts {

rom::Result<void> startRoamers(script::ScriptState &scripts, sim::wild::State &wild, const sim::wild::World &world) {
	for (const std::uint8_t which : std::exchange(scripts.roamersStarted, {})) {
		if (auto r = sim::roamers::start(wild.roamers, which, world.roamerWays, wild.field, world.battle); !r) {
			return std::unexpected(rom::Error{"command 540: " + r.error().message});
		}
	}
	return {};
}

void moveRoamers(std::uint16_t before, const sim::FieldState &state, const sim::FieldState &next,
				 const script::ScriptState &scripts, sim::wild::State &wild, const formats::RoamerWays &ways) {
	if (state.zone != before) {
		sim::roamers::noted(wild.roamers, state.zone);  // a script's warp
	}
	if (next.zone == state.zone) {
		return;
	}
	const bool walked = std::abs(next.x - state.x) + std::abs(next.z - state.z) == 1;
	if (walked && !script::flag(scripts, script::kMarshFlag).value_or(false)) {
		sim::roamers::entered(wild.roamers, next.zone, ways, wild.field);
	} else {
		sim::roamers::noted(wild.roamers, next.zone);
	}
}

rom::Result<sim::roamers::Roamers> roamersOf(const formats::Save &save) {
	sim::roamers::Roamers out{.present = static_cast<std::uint16_t>(save.roamPresent),
							  .previous = static_cast<std::uint16_t>(save.roamPrevious)};
	for (std::size_t i = 0; i < out.each.size(); ++i) {
		const formats::Save::Roamer &r = save.roamers[i];
		out.each[i] = {.zone = static_cast<std::uint16_t>(r.zone), .ivs = r.ivs, .personality = r.personality,
					   .species = r.species, .hp = r.hp, .level = r.level, .status = r.status,
					   .active = r.active != 0, .entry = r.entry};
		if (!sim::roamers::sound(out.each[i])) {
			return std::unexpected(rom::Error{std::format("the save's roaming Pokémon {} is damaged", i)});
		}
	}
	return out;
}

void putRoamers(formats::Save &save, const sim::roamers::Roamers &roamers) {
	save.roamPresent = roamers.present;
	save.roamPrevious = roamers.previous;
	for (std::size_t i = 0; i < roamers.each.size(); ++i) {
		const sim::roamers::Roamer &r = roamers.each[i];
		save.roamers[i] = {.zone = r.zone, .ivs = r.ivs, .personality = r.personality, .species = r.species, .hp = r.hp,
						   .level = r.level, .status = r.status, .active = static_cast<std::uint8_t>(r.active ? 1 : 0),
						   .entry = r.entry};
	}
}

}  // namespace pt::apps::parts
