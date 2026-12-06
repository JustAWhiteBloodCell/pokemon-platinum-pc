#pragma once

#include <cstdint>
#include <vector>

#include "rom/rom.h"

// A zone's events: signs, people, warps and triggers (docs/re/events.md). Fields keep the ROM's values; names that
// are guesses there say so here.
namespace pt::formats {

using rom::Bytes;
using rom::Error;
using rom::Result;

struct Sign {
	std::uint16_t script = 0;
	std::uint16_t kind = 0;  // 0-2; meaning a guess
	std::uint32_t x = 0, z = 0;  // tiles
	std::uint16_t facing = 0;  // 0-5; meaning a guess
};

struct Person {
	static constexpr std::uint16_t noScript = 0xFFFF;
	std::uint16_t id = 0;
	std::uint16_t look = 0, movement = 0, kind = 0, flag = 0;  // meanings guesses
	std::uint16_t script = 0;  // 0 or noScript: none
	std::uint16_t facing = 0, parameter = 0, unknown16 = 0;
	std::uint16_t rangeX = 0, rangeZ = 0;
	std::uint16_t x = 0, z = 0;  // tiles
	std::uint16_t height = 0;  // high half of a 16.16 value (guess)
};

struct Warp {
	static constexpr std::uint16_t elsewhere = 0xFFF;
	std::uint16_t x = 0, z = 0;
	std::uint16_t zone = 0;  // or `elsewhere`
	std::uint16_t arrival = 0;  // a warp of the target zone
};

struct Trigger {
	std::uint16_t script = 0;
	std::uint16_t x = 0, z = 0, width = 0, depth = 0;
	std::uint16_t value = 0, variable = 0;  // runs while variable == value (guess)
};

struct Events {
	std::vector<Sign> signs;
	std::vector<Person> people;
	std::vector<Warp> warps;
	std::vector<Trigger> triggers;
};

// A member of zone_event.narc.
Result<Events> readEvents(Bytes data);

}  // namespace pt::formats
