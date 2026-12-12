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

}  // namespace pt::apps::parts
