#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

// The motions of a move's script that are a rule of the pass alone (docs/design/move-pictures.md): the path of an
// emitter, a Pokémon's tilt and the earthquake. A pass is one of the script's, two frames.
namespace pt::apps {

// Where an emitter is at each pass, across and up in the effects' units; it stays at the last.
using EmitterPath = std::vector<std::array<std::int32_t, 2>>;

struct PathShape {
	std::array<std::int32_t, 2> from{}, to{};  // dots from the screen's middle, right and up
	std::int32_t passes = 1;				   // from one end to the other, at least 1
	std::int32_t height = 0;				   // of the arc over the line, dots; below it under 0
	std::int32_t first = 0, last = 0;		   // the passes of it that are gone
	bool waves = false;						   // up and down about the line, and on at its end (Psywave)
};
[[nodiscard]] EmitterPath emitterPath(const PathShape &shape);

// Flail's user, turned at a pass after the start, of a turn's 65,536; and how far to the right the one it hits is.
inline constexpr std::int32_t kFlailPasses = 34, kFlailedPasses = 24;
[[nodiscard]] std::int32_t flailAt(std::int32_t pass);
[[nodiscard]] std::int32_t flailedAt(std::int32_t pass);
// How large task 31 makes its user, of 256, its feet where they are.
inline constexpr std::int32_t kGrownPasses = 42;  // the script waits on after its own size is back
[[nodiscard]] std::uint32_t grownAt(std::int32_t pass);

// Fake Out's black sides that close over the background, and how white both are, of 16: once all is white, they are gone.
struct Shutter {
	std::int32_t dots = 0;	// from each side
	std::uint8_t white = 0;
	bool operator==(const Shutter &) const = default;
};
inline constexpr std::int32_t kShutterPasses = 29;
[[nodiscard]] Shutter shutterAt(std::int32_t pass);
// Night Shade's target goes black and back, shaking as it goes: the black of 16 and the dots to the right.
struct Darkened {
	std::uint8_t strength = 0;
	std::int32_t right = 0;
	bool operator==(const Darkened &) const = default;
};
inline constexpr std::int32_t kDarkenedPasses = 36;
[[nodiscard]] Darkened darkenedAt(std::int32_t pass);

// Vital Throw's user goes round once, pushes forward and steps back; its target flies after it. A foe's the other way.
struct Thrown {
	std::int32_t ring = 0;	// the user's pass of kThrowRing, or 0
	std::int32_t user = 0, target = 0;	// dots to the right
	bool operator==(const Thrown &) const = default;
};
inline constexpr std::int32_t kThrowRing = 64, kThrownPasses = 90;
[[nodiscard]] Thrown thrownAt(std::int32_t pass);

// And Fake Out's target, of 256 with its feet where they are: tall and thin, and back.
struct Startle {
	std::uint32_t wide = 256, high = 256;
	std::int32_t right = 0;
	bool operator==(const Startle &) const = default;
};
inline constexpr std::int32_t kStartlePasses = 11;
[[nodiscard]] Startle startleAt(std::int32_t pass);

// How a Pokémon is turned at a pass after the start: `steps` of kTiltStep, clockwise above 0.
inline constexpr std::int32_t kTiltStep = 910;	// of a turn's 65536: 5 degrees
inline constexpr std::int32_t kTiltPasses = 33;
struct Tilt {
	std::int32_t steps = 0, down = 0;  // dots
};
[[nodiscard]] Tilt tiltAt(std::int32_t pass);

// Where a Pokémon on a ring is `pass` passes on, dots right and down of its place: a turn goes `wide` to each side, the
// other way under 0, and `high` up and down about `down` under the place.
struct Ring {
	std::int32_t passes = 1, wide = 16, high = 4, down = 8;
};
[[nodiscard]] std::array<std::int32_t, 2> ringAt(std::int32_t pass, const Ring &ring);

// The earthquake at a pass after the start: dots right of their places, and the background's colour.
struct Quake {
	std::int32_t pokemon = 0, ground = 0;
	std::uint8_t strength = 0;	// of 16
	bool white = false;			// or black
	bool operator==(const Quake &) const = default;
};
inline constexpr std::int32_t kQuakePasses = 160;
[[nodiscard]] Quake quakeAt(std::int32_t pass);

// The shine that slides over the user (83) at a pass after the command: the dot of its picture at the screen's left edge,
// and its light and the Pokémon's own, of 16. None while it is not seen.
struct Shine {
	std::int32_t left = 0;
	std::uint8_t own = 0, under = 0;
	bool operator==(const Shine &) const = default;
};
inline constexpr std::int32_t kShinePasses = 38;  // until the script goes on
[[nodiscard]] std::optional<Shine> shineAt(std::int32_t pass);

// Frames a script waits at a 66 from its cry's start, by the frames its wave lasts and its mode (move-pictures.md,
// Cries); `frames` 0 for a length not known: as most do.
[[nodiscard]] std::uint32_t cryHold(double frames, std::uint8_t mode);

}  // namespace pt::apps
