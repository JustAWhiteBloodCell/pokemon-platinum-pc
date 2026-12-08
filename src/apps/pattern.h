#pragma once

#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <vector>

#include "render/renderer.h"

namespace pt::apps {

// A stand-in for the simulation until the game runs: a moving test pattern of our own making, no game content. It has
// the simulation's shape (docs/design/scripting.md): all of its state is one value, a step is a function of that state
// and the step's input, and the state saves and loads whole. Drawing only reads it.
//
// Main screen: a scrolling checkerboard, a bar that moves one DS pixel to the right each step, a turning triangle that
// the input moves, and the step count in binary as 16 cells along the bottom (lit: bit set, least significant on the
// left). Other screen: a gradient, a bar that moves one pixel down each step, and the same count.
struct PatternState {
	std::uint64_t steps = 0;
	std::int32_t x = 0, y = 0;  // the triangle's offset from the middle, in DS pixels, within kReach
	bool operator==(const PatternState &) const = default;
};

// What the player holds down during one step.
struct PatternInput {
	std::int32_t dx = 0, dy = 0;  // -1, 0 or 1
};

inline constexpr std::int32_t kReach = 64;

[[nodiscard]] PatternState step(const PatternState &state, const PatternInput &input);

// Versioned and checksummed; a state of another version, or a damaged one, is refused whole.
[[nodiscard]] std::vector<std::uint8_t> save(const PatternState &state);
[[nodiscard]] std::expected<PatternState, std::string> load(std::span<const std::uint8_t> bytes);

// Turns a state into a scene. Holds the scene's storage, and nothing of the simulation's.
class PatternView {
public:
	static constexpr std::uint32_t kBarWidth = 4;  // DS pixels
	static constexpr std::uint32_t kCells = 16, kCellHeight = 8;
	// Colors the renderer keeps: 5 bits each, widened to 8 (as the DS's are).
	static constexpr std::array<std::uint8_t, 4> kBar{255, 66, 33, 255}, kLit{66, 255, 99, 255}, kUnlit{24, 24, 24, 255};

	// The checkerboard, 16 by 16 texels in squares of 4.
	static render::Picture checker();
	// The picture of the state. It points into this object, and holds until the next call. The texture is one made
	// from checker() by the renderer that draws the scene.
	render::Scene scene(const PatternState &state, const render::Texture &checker);

private:
	std::vector<render::Vertex> vertices_;
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> main_, other_;
};

}  // namespace pt::apps
