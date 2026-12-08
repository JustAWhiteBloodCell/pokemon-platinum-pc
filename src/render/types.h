#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace pt::render {

struct Error {
	std::string message;
};

struct Extent {
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	bool operator==(const Extent &) const = default;
};

// One of the DS's two screens, in its own pixels.
inline constexpr Extent kDsScreen{256, 192};

// Which screens the picture holds. A render setting only: the simulation is the same with either (docs/design/pc.md R2).
enum class Layout {
	One,   // the main picture alone, the default
	Both,  // both screens, the main one above, as the DS has them, for comparing with the harness
};

// Accurate and Enhanced are only settings: one renderer draws both, and the simulation never sees them.
struct Settings {
	std::uint32_t scale = 1;  // of the DS's resolution, 1 to 8
	bool smooth = false;      // linear filtering when the picture is scaled to the window; else nearest
	Layout layout = Layout::One;

	static Settings accurate() { return {}; }
	static Settings enhanced() { return {.scale = 4, .smooth = true}; }
	bool operator==(const Settings &) const = default;
};

struct Vertex {
	std::array<float, 3> position;      // clip coordinates of its screen, before the screen's transform
	std::array<std::uint8_t, 4> color;  // RGBA, multiplied with the texture
	std::array<float, 2> uv{};
};

// Column-major. To Vulkan's clip space: y down, depth 0 to 1.
using Matrix = std::array<float, 16>;
inline constexpr Matrix kIdentity{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

class Texture;

enum class Filter { Nearest, Linear };

struct Sampling {
	Filter filter = Filter::Nearest;
	bool clamp = false;  // else repeat
};

// How a color is combined with what is already drawn.
enum class Blend { None, Mix };
inline constexpr std::size_t kBlends = 2;

struct Material {
	const Texture *texture = nullptr;  // none: plain vertex colors. Made by the renderer that draws the scene.
	Blend blend = Blend::None;
	bool operator==(const Material &) const = default;
};

// Indices first to first + count of the scene are drawn with the material.
struct Batch {
	std::uint32_t first = 0;
	std::uint32_t count = 0;
	Material material;
};

// What one screen shows: batches drawn in order, with depth, over a clear color.
struct Screen {
	std::span<const Batch> batches;
	Matrix transform = kIdentity;
	std::array<float, 4> clear{0, 0, 0, 1};
};

// The triangles are sent to the device for each picture. With Layout::One only main is drawn.
struct Scene {
	std::span<const Vertex> vertices;
	std::span<const std::uint32_t> indices;  // triangles
	Screen main;
	Screen other;
};

struct Picture {
	Extent extent;
	std::vector<std::uint8_t> rgba;  // first row the uppermost
};
// A Picture's pixel: red, green, blue, then alpha.
inline constexpr std::size_t kRgbaBytes = 4, kAlpha = 3, kColorChannels = 3;
inline constexpr std::uint8_t kOpaque = 255;

}  // namespace pt::render
