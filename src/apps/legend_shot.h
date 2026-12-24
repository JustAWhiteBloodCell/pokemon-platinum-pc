#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "apps/game_audio.h"
#include "assets/zone_camera.h"
#include "rom/rom.h"
#include "script/state_types.h"

// What the Spear Pillar scene (763) shows on a frame, and its sounds (docs/design/field-menus.md, The Spear Pillar
// scene): which models stand where, at which frame of their animations, the camera, and how white or black the picture
// is. It follows the simulation's run (sim/legend_scene.h) and never changes it.
namespace pt::apps {

inline constexpr std::size_t kLegendParts = 27;  // of the simulation's timeline

// The scene's frames as the picture has seen them. The run keeps no time but its part's own; what loops or walks on
// through a message needs how long ago a part began. A state loaded in mid-scene counts from its loading.
struct LegendClock {
	static constexpr std::uint32_t kLongAgo = 1 << 20;  // a part whose beginning was not seen began at 0
	bool seen = false;
	std::uint32_t now = kLongAgo;
	std::array<std::uint32_t, kLegendParts> began{};  // for a part with a message, when the message was over
	std::uint8_t part = 0;
	std::uint32_t frame = 0;
	bool over = false;
	bool operator==(const LegendClock &) const = default;
};
void follow(LegendClock &clock, const script::LegendRun &run);

inline constexpr std::size_t kLegendSlots = 4;  // animations of a model, each at its own frame
// A model of the scene's archive with its animations; `girl` in its place, with animation `girlAnimation`, for a girl.
struct LegendActor {
	std::uint32_t model = 0;
	std::array<std::uint32_t, kLegendSlots> animations{};
	std::uint8_t count = 0;  // of `animations`
	std::uint32_t girl = 0, girlAnimation = 0;
};
enum class LegendRole : std::uint8_t {
	Floor, Pillars, Glow, Dialga, Palkia, Player, Cyrus, Shadow, Portal,         // scene 0; most again in scene 2
	Lights, Uxie, Mesprit, Azelf,                                                // scene 1
	Chain, Rocks, FirstHole, Hole, Rising, Risen, Roaring, Hovering, Attacking,  // scene 2
	Count
};
[[nodiscard]] const LegendActor &actorOf(LegendRole role);

// An actor in the picture. An animation's frame past its last wraps round for a slot that loops, else stays on it.
struct LegendShown {
	LegendRole role = LegendRole::Floor;
	std::array<float, 3> at{}, scale{1, 1, 1};
	std::array<std::uint32_t, kLegendSlots> frames{};
	std::array<bool, kLegendSlots> loops{};
	bool operator==(const LegendShown &) const = default;
};
struct LegendShot {
	std::vector<LegendShown> shown;  // in the order drawn; none: the scene's picture is not up
	assets::FieldCamera camera;
	std::array<float, 3> target{};
	float white = 0, black = 0;  // how much of the picture each covers, 0 to 1
};

// The frames people step through by mode, a row of the game's table a mode (overlay 100): five words, the last none.
inline constexpr rom::CodeTable kLegendWalkTable{100, 0x45C4};
inline constexpr std::size_t kLegendWalks = 9, kLegendWalkFrames = 4;
using LegendWalks = std::array<std::array<std::uint32_t, kLegendWalkFrames>, kLegendWalks>;
[[nodiscard]] rom::Result<LegendWalks> readLegendWalks(const rom::Image &image);

[[nodiscard]] LegendShot legendShot(const script::LegendRun &run, const LegendClock &clock,
									const LegendWalks &walks);

// The sounds but the cries that start on the run's frame.
[[nodiscard]] std::vector<PannedSound> legendSounds(const script::LegendRun &run);

}  // namespace pt::apps
