#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "rom/rom.h"

// Where the overworld is looked at from (docs/design/overworld-view.md, "The field camera"). Values are as the game
// keeps them in its camera: angles in 65536ths of a turn, lengths in model units (a tile is 16).
namespace pt::assets {

// Column-major, to multiply column vectors; to Vulkan's clip space (y down, depth 0 to 1), as render::Matrix.
using ClipMatrix = std::array<float, 16>;

// The game's setting 0, Route 201's and most outdoor zones' (docs/design/overworld-view.md): the eye is a fixed offset
// from the point looked at (the player); the projection is the sine and cosine of half the vertical field of view, the
// aspect, and the near and far planes. A flat one has no perspective: its picture is as high as the field of view is at
// the point looked at. Lengths in model units (a tile is 16), from the game's 4096ths.
struct FieldCamera {
	std::array<float, 3> offset{0, 2340897 / 4096.0f, 1404538 / 4096.0f};  // eye minus the point looked at
	float sin = 576 / 4096.0f, cos = 4055 / 4096.0f;  // of half the field of view: 0x5C1 of 65536 in the game's table
	float near = 150, far = 900;
	bool flat = false;
	bool operator==(const FieldCamera &) const = default;
};

// The camera's settings, 17 rows of 24 bytes in overlay 5: a zone's is the one its header's byte 0x15 names.
inline constexpr rom::CodeTable kCameraTable{5, 0x27D64};
inline constexpr std::size_t kCameraSettings = 17, kCameraRow = 24;
// The Canalave Gym's own near and far planes, in place of its setting's.
inline constexpr std::uint16_t kCanalaveGym = 35;
inline constexpr float kCanalaveNear = 100, kCanalaveFar = 1700;
// The Distortion World's zones, whose headers name the insides' setting, take the outdoor one with a far plane and a
// half field of view of their own; the last floor but one keeps the setting's field of view
// (tools/harness/distortion_camera.py).
inline constexpr std::uint16_t kDistortionFirst = 573, kDistortionLast = 583, kDistortionNarrow = 582;
inline constexpr std::size_t kOutdoorSetting = 0;
inline constexpr std::uint32_t kDistortionHalfView = 1665;
inline constexpr float kDistortionFar = 1700;

// The table's settings; refused: a table cut short, a camera turned other than down, a distance or field of view of
// nothing, planes out of order.
[[nodiscard]] rom::Result<std::vector<FieldCamera>> parseCameras(std::span<const std::uint8_t> table);

struct FieldCameras {
	std::vector<FieldCamera> settings;
	std::vector<std::uint8_t> byZone;  // each below settings.size()
	// Setting 0 for a zone past the zones.
	[[nodiscard]] FieldCamera of(std::uint16_t zone) const;
};
[[nodiscard]] rom::Result<FieldCameras> readCameras(const rom::Image &image);

// The game's own camera block, every value in 4096ths: what tools/harness/zone_camera.py reads from RAM.
struct GameCamera {
	std::array<std::int32_t, 3> eye{}, target{};
	std::int32_t sin = 0, cos = 0, aspect = 0, near = 0, far = 0;
};

ClipMatrix gameView(const GameCamera &camera);

// The camera looking at `focus` from above and behind it, for a picture of `aspect` (width / height).
ClipMatrix fieldView(const FieldCamera &camera, std::array<float, 3> focus, float aspect);

// From straight above, a box (x and z from `low` to `high`) filling the picture.
ClipMatrix overview(std::array<float, 3> low, std::array<float, 3> high, float aspect);

}  // namespace pt::assets
