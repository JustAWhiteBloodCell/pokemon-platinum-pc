#pragma once

#include <cstdint>
#include <optional>

// The Distortion World's part of the field state (docs/design/distortion-world.md, State), apart from its rules
// (sim/distortion.h) so that the field state can hold it.
namespace pt::sim::distortion {

// The surface the player walks on (distortion-world.md, Planes): a region's face f gives plane f + kFirstRegionPlane.
enum class Plane : std::uint8_t { Normal = 1, Floor = 2, WallA = 3, WallB = 4, Ceiling = 5 };
inline constexpr std::uint8_t kFirstRegionPlane = 2;

// The ops of a sequence (distortion-world.md, Step triggers and sequences): op kOpEnd ends one.
inline constexpr std::uint8_t kOpCount = 18, kOpEnd = 18;

// A plane transition being played: its record in the zone's list and the frames done.
struct Turn {
	std::uint8_t transition = 0;
	std::uint8_t frame = 0;
	bool operator==(const Turn &) const = default;
};

// A sequence being played: which (an index into Tables::sequences), its op, the op's step routine, and a counter the
// routine keeps.
struct Running {
	std::uint16_t sequence = 0;
	std::uint8_t op = 0;
	std::uint8_t routine = 0;
	std::uint16_t counter = 0;
	bool operator==(const Running &) const = default;
};

// The Distortion World's part of the field state: saved with it.
struct State {
	Plane plane = Plane::Normal;
	std::optional<std::uint8_t> region;  // the current region's index in the zone's list
	std::uint32_t flags = 0;             // the overlay's own flags: condition kind 7 tests them, op 8 sets them
	std::optional<Turn> turn;
	std::optional<Running> sequence;
	bool operator==(const State &) const = default;
};

}  // namespace pt::sim::distortion
