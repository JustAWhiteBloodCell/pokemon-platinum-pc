#pragma once

#include <cstdint>
#include <vector>

#include "render/renderer.h"

namespace pt::apps {

// A stand-in for the simulation until the game runs: a moving test pattern of our own making, no game content. Its
// whole state is how many steps have run, so a step is visible and countable in every picture.
//
// Main screen: a scrolling checkerboard, a bar that moves one DS pixel to the right each step, a turning triangle, and
// the step count in binary as 16 cells along the bottom (lit: bit set, least significant on the left).
// Other screen: a gradient, a bar that moves one pixel down each step, and the same count.
class Pattern {
public:
	static constexpr std::uint32_t kBarWidth = 4;  // DS pixels
	static constexpr std::uint32_t kCells = 16, kCellHeight = 8;
	static constexpr std::array<std::uint8_t, 4> kBar{255, 64, 32, 255}, kLit{64, 255, 96, 255}, kUnlit{24, 24, 24, 255};

	void step() { ++steps_; }
	std::uint64_t steps() const { return steps_; }

	// The checkerboard, 16 by 16 texels in squares of 4.
	static render::Picture checker();
	// The picture of the current step. It points into this object, and holds until the next call. The texture is one
	// made from checker() by the renderer that draws the scene.
	render::Scene scene(const render::Texture &checker);

private:
	std::uint64_t steps_ = 0;
	std::vector<render::Vertex> vertices_;
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> main_, other_;
};

}  // namespace pt::apps
