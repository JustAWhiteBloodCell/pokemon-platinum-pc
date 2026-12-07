#pragma once

#include <cstdint>

// The game's linear congruential generator (docs/re/rng.md, G1). The field and the battle each keep one, with the
// same formula (docs/re/battle.md, "The battle's generator").
namespace pt::sim {

struct Lcg {
	std::uint32_t state = 0;

	// One draw: advance, then the new state's high 16 bits (the value every caller seen receives).
	std::uint16_t next() {
		state = state * 0x41C64E6Du + 0x6073u;
		return static_cast<std::uint16_t>(state >> 16);
	}
	bool operator==(const Lcg &) const = default;
};

}  // namespace pt::sim
