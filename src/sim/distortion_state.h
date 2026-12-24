#pragma once

#include <cstdint>
#include <optional>

// The Distortion World's part of the field state (docs/design/distortion-world.md, State), apart from its rules
// (sim/distortion.h) so that the field state can hold it.
namespace pt::sim::distortion {

// The surface the player walks on (distortion-world.md, Planes): a region's face f gives plane f + kFirstRegionPlane.
enum class Plane : std::uint8_t { Normal = 1, Floor = 2, WallA = 3, WallB = 4, Ceiling = 5 };
inline constexpr std::uint8_t kFirstRegionPlane = 2;
// The Distortion World's zones (distortion-world.md), where plane 1's walk hops over 0x5A-0x5D.
inline constexpr std::uint16_t kFirstZone = 573, kLastZone = 583;

// The ops of a sequence (distortion-world.md, Step triggers and sequences): op kOpEnd ends one.
inline constexpr std::uint8_t kOpCount = 18, kOpEnd = 18;

// A plane transition being played: its record in the zone's list and the frames done.
struct Turn {
	std::uint8_t transition = 0;
	std::uint8_t frame = 0;
	bool operator==(const Turn &) const = default;
};

inline constexpr std::uint8_t kSequenceStep = 2;
// A sequence being played: which (an index into Tables::sequences), its op, the op's step routine, and the steps the
// routine has counted. The game steps it every kSequenceStep frames.
struct Running {
	std::uint16_t sequence = 0;
	std::uint8_t op = 0;
	std::uint8_t routine = 0;
	std::uint16_t counter = 0;
	std::uint8_t rest = 0;  // frames until the next step
	bool operator==(const Running &) const = default;
};

// A lift's ride (distortion-world.md, Lifts): the zone it started in, the lift's index in that zone's list, the
// frames since the step onto it ended or since its row started again, and the ride row it is on: the lift's, then
// each row's next until the last (RideRow::word).
struct Ride {
	std::uint16_t zone = 0;
	std::uint8_t lift = 0;
	std::uint16_t frame = 0;
	std::uint16_t row = 0;
	bool operator==(const Ride &) const = default;
};

// The lifts' bits (distortion-world.md, Lifts): bit k puts up the lifts of condition k; rides set and clear them.
inline constexpr std::uint16_t kLiftBits = 11, kNoLiftBit = 11;
// The word as overlay 9's first setup writes it, on 221's way into 573: bits 3 and 7 (`confirmed` by
// tools/harness/distortion_lift_bits.py). The game writes 0x69F instead when that setup is in 581; not made.
inline constexpr std::uint16_t kFirstLiftBits = 0x88;

// The Distortion World's part of the field state: saved with it.
struct State {
	Plane plane = Plane::Normal;
	std::optional<std::uint8_t> region;  // the current region's index in the zone's list
	std::optional<Turn> turn;
	std::optional<Running> sequence;
	std::optional<Ride> ride;
	std::uint16_t liftBits = kFirstLiftBits;  // the game keeps them in its save
	// The groups of floating floors shown or hidden otherwise than the zone's list has them at first, a bit each.
	std::uint32_t changedFloors = 0;
	bool operator==(const State &) const = default;
};

}  // namespace pt::sim::distortion
