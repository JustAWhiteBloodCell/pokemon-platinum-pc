#pragma once

#include <array>
#include <cstdint>

// Where the overworld is looked at from (docs/design/overworld-view.md, "The field camera"). Values are as the game
// keeps them in its camera: angles in 65536ths of a turn, lengths in model units (a tile is 16).
namespace pt::assets {

// Column-major, to multiply column vectors; to Vulkan's clip space (y down, depth 0 to 1), as render::Matrix.
using ClipMatrix = std::array<float, 16>;

// As the game keeps it on Route 201 (read in the harness, docs/design/overworld-view.md): the eye is a fixed offset
// from the point looked at (the player); the projection is the sine and cosine of half the vertical field of view, the
// aspect, and the near and far planes. Lengths in model units (a tile is 16), from the game's 4096ths.
struct FieldCamera {
	std::array<float, 3> offset{0, 2340897 / 4096.0f, 1404538 / 4096.0f};  // eye minus the point looked at
	float sin = 576 / 4096.0f, cos = 4055 / 4096.0f;  // of half the field of view: 0x5C1 of 65536 in the game's table
	float near = 150, far = 900;
};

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
