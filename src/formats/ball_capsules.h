#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Ball Capsules as a save has them (docs/design/ball-capsules.md): 12 designs in section 21, and in a party member's
// battle values the number of its capsule and a design of its own.
namespace pt::formats {

inline constexpr std::size_t kBallCapsules = 12, kCapsuleSeals = 8, kSealBytes = 3;
inline constexpr std::size_t kDesignBytes = kCapsuleSeals * kSealBytes;
// In a party entry's battle values.
inline constexpr std::size_t kHeldCapsuleAt = 5, kHeldDesignAt = 0x4C;
static_assert(kHeldDesignAt + kDesignBytes == 100);

// Eight seals of an id (0 none), an x and a y, the seal's middle on the editor's screen.
using CapsuleDesign = std::array<std::uint8_t, kDesignBytes>;

// A party member's capsule since play started, found by its personality: the capsule's number from 1, 0 for none. The
// design is the member's own and stays when the capsule goes.
struct HeldCapsule {
	std::uint32_t personality = 0;
	std::uint8_t number = 0;
	CapsuleDesign design{};
	bool operator==(const HeldCapsule &) const = default;
};
inline constexpr std::size_t kMostHeldCapsules = 6;	 // the party's

}  // namespace pt::formats
