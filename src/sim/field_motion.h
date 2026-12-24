#pragma once

#include <cstdint>

// How the player and people stand and move on the field (docs/re/field-movement.md).
namespace pt::sim {

// Our own numbering, not the game's.
enum class Facing : std::uint8_t { Up = 0, Down = 1, Left = 2, Right = 3 };  // up is -z, left is -x
// Hop: the jump between the bank and the water, which moves a tile as a walk does (field-movement.md, Surfing).
// Jump: over a ledge, two tiles (field-movement.md, Ledges). Slide: back down a slope a tile, facing up; Slope: a step
// on a slope's tile, carried down or climbed (field-movement.md, Slopes). IceBack: down a rise of ice the slide could
// not climb, a tile, as Slide (ice-and-snow.md, Rises). Leap: the Distortion World's hop over 0x5A-0x5D,
// three tiles (distortion-world.md, The hop on 0x5A-0x5D). Caught: held on a push tile just stepped onto; Spin: a tile
// of its way, turning round, whose way is `speed` (field-movement.md, Push tiles).
enum class Motion : std::uint8_t {
	Stand = 0, Turn = 1, Walk = 2, Run = 3, Bump = 4, Hop = 5, Push = 6, Jump = 7, Slide = 8, Slope = 9, Ice = 10,
	Leap = 11, IceBack = 12, Struggle = 13, Caught = 14, Spin = 15
};
inline constexpr Motion kLastMotion = Motion::Spin;
// The frame of a Spin that looks past its tile: the player stops after it, or `sliding` stays.
inline constexpr int kSpinLooks = 14;
// How the player goes: the game's player state word, 1 on the bike (field-movement.md, The bicycle) and 2 while
// surfing (field-movement.md, Surfing).
enum class Ride : std::uint8_t { Walk = 0, Bike = 1, Surf = 2 };
// The bike's speed levels, 0 standing to the fastest (field-movement.md, The bicycle).
inline constexpr std::uint8_t kBikeTopSpeed = 3;
// The tiles a ledge's jump moves the player (field-movement.md, Ledges).
inline constexpr std::int32_t kLedgeTiles = 2;
// The tiles the Distortion World's hop moves the player (distortion-world.md, The hop on 0x5A-0x5D).
inline constexpr std::int32_t kLeapTiles = 3;

}  // namespace pt::sim
