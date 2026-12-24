#pragma once

#include <cstdint>

// The Snowpoint Gym's snowballs (docs/re/ice-and-snow.md, Snowballs): people of look 118. One blocks like anyone else,
// until a player who slides with a slide count of 1 or more breaks it.
namespace pt::sim {

inline constexpr std::uint16_t kSnowballLook = 118;

// A snowball breaking where it stood: gone from the people at once, and only drawn, for kSnowballFrames.
struct BrokenSnowball {
	std::int32_t x = 0, z = 0, y = 0;  // its tile, and its height in 20.12
	std::uint8_t elapsed = 0;          // frames since it broke
	bool operator==(const BrokenSnowball &) const = default;
};
// Its animation (fldeff.narc member 165) has 11 frames and moves on every other frame (`likely`).
inline constexpr std::uint8_t kSnowballPictures = 11, kSnowballPictureEvery = 2;
inline constexpr std::uint8_t kSnowballFrames = kSnowballPictures * kSnowballPictureEvery;

}  // namespace pt::sim
