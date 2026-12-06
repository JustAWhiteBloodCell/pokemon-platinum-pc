#pragma once

#include <array>

// Where the overworld is looked at from. Every value of the field camera here is a guess, chosen so that about 16 by
// 12 tiles fill the DS's screen as they appear to in play, until a harness run reads the game's camera
// (docs/design/overworld-view.md, open-items.md O22).
namespace pt::assets {

// Column-major, to multiply column vectors; to Vulkan's clip space (y down, depth 0 to 1), as render::Matrix.
using ClipMatrix = std::array<float, 16>;

struct FieldCamera {
	float pitch = 0.87f;          // radians below the horizon, about 50 degrees: a guess
	float distance = 340;         // from the point looked at, in model units (a tile is 16): a guess
	float fieldOfView = 0.52f;    // vertical, radians, about 30 degrees: a guess
	float yaw = 0;                // radians; 0 looks north (towards -z), as the game's camera does in towns
};

// The camera looking at `focus` from above and behind it, for a picture of `aspect` (width / height).
ClipMatrix fieldView(const FieldCamera &camera, std::array<float, 3> focus, float aspect);

// From straight above, a box (x and z from `low` to `high`) filling the picture.
ClipMatrix overview(std::array<float, 3> low, std::array<float, 3> high, float aspect);

}  // namespace pt::assets
