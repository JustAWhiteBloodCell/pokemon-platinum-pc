// The Poké Radar in the wild part of play (docs/re/encounters.md, The Poké Radar): its use, a step onto a patch and
// the battle's end. The patches and the chain are sim/radar.h's.

#include "sim/wild_internal.h"

#include <format>
#include <utility>

namespace pt::sim::wild {
namespace {

std::unexpected<Error> fail(std::string message) {
	return std::unexpected(Error{std::move(message)});
}

// The shiny Pokémon of a patch: its personality's draws, then the IVs' two and one more, as any wild one's.
Result<battle::Battler> shinyOne(State &next, const World &world, const WildEncounter &met) {
	constexpr std::uint32_t kIvsHalf = 0x7FFF;
	const auto ids = static_cast<std::uint16_t>((next.trainerId >> 16) ^ (next.trainerId & 0xFFFF));
	const std::uint32_t personality = radar::shinyPersonality(next.field, ids);
	const std::uint32_t low = next.field.next() & kIvsHalf;
	const std::uint32_t ivs = low | (next.field.next() & kIvsHalf) << 15;
	next.field.next();
	return battle::fixedPokemon(met.species, met.level, personality, ivs, world.battle);
}

}  // namespace

RadarUse useRadar(State &state, const RadarPlace &place) {
	if (state.radar.charge < radar::kFullCharge) {
		return RadarUse::NotCharged;
	}
	state.radar.charge = 0;
	if (!radar::place(state.radar, state.field, place.x, place.z, place.isGrass)) {
		return RadarUse::NoPatch;
	}
	radar::settle(state.radar, state.field, false);
	return RadarUse::Placed;
}

Result<bool> patchStep(State &state, const World &world, std::uint16_t zone, std::uint8_t behaviour, const When &when,
					   const RadarPlace &place) {
	const auto at = radar::patchAt(state.radar, place.x, place.z);
	if (!at) {
		return false;
	}
	if (state.battle || state.doubles) {
		return fail("wild: the field stepped during a battle");
	}
	const auto fighter = lead(state);
	const std::uint16_t id = zone < world.zoneRecords.size() ? world.zoneRecords[zone] : formats::Zone::noEncounters;
	if (!fighter || id >= world.records.size() || !world.records[id]) {
		return fail(std::format("wild: a patch of the Poké Radar in zone {} with nothing to meet", zone));
	}
	State next = state;
	const radar::Patch patch = next.radar.patches[*at];
	next.field.next();  // the step's check, which a patch passes at any value
	auto drawn = radar::chained(next.radar, patch);
	if (!drawn) {
		auto slot = radarDraw(next.field, *world.records[id], when.hour, when.swarm, patch.kind);
		if (!slot) {
			return std::unexpected(slot.error());
		}
		if (!*slot) {
			return false;
		}
		drawn = **slot;
	}
	const WildEncounter met = radar::met(next.radar, patch, *drawn);
	auto enemy = patch.shiny ? shinyOne(next, world, met)
							 : battle::wildPokemon(next.field, met.species, met.level, world.battle);
	if (!enemy) {
		return std::unexpected(enemy.error());
	}
	// The next patches, round the battle's tile. After an ended chain the draws are made all the same.
	if (next.radar.active) {
		radar::place(next.radar, next.field, place.x, place.z, place.isGrass);
	} else {
		radar::Radar dropped;
		radar::place(dropped, next.field, place.x, place.z, place.isGrass);
	}
	if (auto r = engage(next, world, *fighter, *enemy, zone, behaviour); !r) {
		return std::unexpected(r.error());
	}
	next.metIn = zone;
	next.onPatch = true;
	next.steps = 0;
	state = std::move(next);
	return true;
}

void radarAfter(State &next) {
	const bool goesOn = std::exchange(next.onPatch, false) && next.radar.active &&
						(next.last == Outcome::Won || next.last == Outcome::Caught);
	if (goesOn) {
		radar::settle(next.radar, next.field, next.last == Outcome::Caught);
	} else {
		radar::clear(next.radar);
	}
}

}  // namespace pt::sim::wild
