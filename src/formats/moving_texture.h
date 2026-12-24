#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "rom/rom.h"

// The zones' textures that move, member 0 of data/fldtanime.narc (docs/re/moving-textures.md).
namespace pt::formats {

struct MovingTexture {
	struct Step {
		std::uint8_t picture = 0;  // a texture of the row's own member
		std::uint16_t frames = 0;  // shown for so many
	};
	std::string name;  // of the texture its pictures take the place of
	std::vector<Step> steps;

	// The picture shown `frame` frames after the start, round and round.
	[[nodiscard]] std::uint8_t pictureAt(std::uint64_t frame) const;
};

// The table's rows; row k's pictures are the archive's member k + 1.
[[nodiscard]] rom::Result<std::vector<MovingTexture>> readMovingTextures(std::span<const std::uint8_t> file);

}  // namespace pt::formats
