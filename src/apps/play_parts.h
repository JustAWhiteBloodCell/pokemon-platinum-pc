#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>

#include "apps/play.h"
#include "sim/options.h"

// What the play_*.cpp files share and nothing else uses: the box's frame style, the text's timing after a press, the
// party's field abilities, and small conversions.

namespace pt::apps::parts {

inline std::uint8_t frameOf(std::uint16_t options) {
	return sim::options::fromWord(options).at(sim::options::Row::Frame);
}

// A fresh press's letter comes this many frames after it; a turned page's first letter as many after the press, or one
// fewer at the fastest speed (options.md, Text speed).
inline constexpr std::uint8_t kSpedAfter = 3, kTurnWait = 3;

inline sim::Party partyOf(const sim::wild::State &wild) {
	// Move 57 is Surf.
	const bool surfer = std::ranges::any_of(wild.party, [](const sim::battle::Battler &b) {
		return std::ranges::find(b.moves, std::uint16_t{57}) != b.moves.end();
	});
	return {wild.badges, surfer};
}

inline std::array<float, 3> units(const std::array<std::int32_t, 3> &p) {
	return {static_cast<float>(p[0]) / 4096, static_cast<float>(p[1]) / 4096, static_cast<float>(p[2]) / 4096};
}

inline double msSince(std::chrono::steady_clock::time_point began) {
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
}

// 540's starts (script::ScriptState::roamersStarted), made and cleared (play_roamers.cpp).
[[nodiscard]] rom::Result<void> startRoamers(script::ScriptState &scripts, sim::wild::State &wild,
											 const sim::wild::World &world);
// The roaming Pokémon as the player's zone goes from `before` to `state`'s by a script and on to `next`'s by the step.
void moveRoamers(std::uint16_t before, const sim::FieldState &state, const sim::FieldState &next,
				 const script::ScriptState &scripts, sim::wild::State &wild, const formats::RoamerWays &ways);
// The save's records, refused if one is damaged, and back.
[[nodiscard]] rom::Result<sim::roamers::Roamers> roamersOf(const formats::Save &save);
[[nodiscard]] sim::radar::Radar radarOf(const formats::Save &save);  // the Poké Radar's saved part (play_radar.cpp)
void putRadar(formats::Save &save, const sim::radar::Radar &radar);
void putRoamers(formats::Save &save, const sim::roamers::Roamers &roamers);

}  // namespace pt::apps::parts
