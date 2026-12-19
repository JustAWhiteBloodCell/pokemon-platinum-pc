#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "fs/tree.h"
#include "rom/rom.h"
#include "script/runner.h"

// The Battle Frontier scene's graphics sets' animations, which 44, 49 and 51 time (frontier-scripts.md, Scene
// commands): overlay 104's table of four sets names each set's members of frontier_obj.narc.
namespace pt::frontier {

inline constexpr rom::CodeTable kObjectSetTable{104, 0x13AF8};
inline constexpr std::size_t kObjectSetCount = 4, kObjectSetStride = 0x34, kObjectSetAnimation = 0x20;

struct SceneAnimations {
	std::array<std::vector<script::SceneAnimation>, kObjectSetCount> sets;

	std::optional<script::SceneAnimation> of(std::uint16_t set, std::uint16_t sequence) const;
};

// Each set's animation sequences: their lengths in ticks (the sum of their frames' lengths) and whether they loop.
[[nodiscard]] rom::Result<SceneAnimations> readSceneAnimations(const rom::Image &image, const fs::Tree &tree);

}  // namespace pt::frontier
