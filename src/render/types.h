#pragma once

#include <array>
#include <cstdint>
#include <optional>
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

// How many screens a layout draws.
[[nodiscard]] constexpr std::uint32_t screensOf(Layout layout) { return layout == Layout::Both ? 2 : 1; }

inline constexpr std::uint32_t kMinScale = 1, kMaxScale = 8, kEnhancedScale = 4;

// Accurate and Enhanced are only settings: one renderer draws both, and the simulation never sees them.
struct Settings {
	std::uint32_t scale = kMinScale;  // of the DS's resolution, kMinScale to kMaxScale
	bool smooth = false;      // linear filtering when the picture is scaled to the window; else nearest
	Layout layout = Layout::One;

	static Settings accurate() { return {}; }
	static Settings enhanced() { return {.scale = kEnhancedScale, .smooth = true}; }
	bool operator==(const Settings &) const = default;
};

struct Vertex {
	std::array<float, 3> position;      // clip coordinates of its screen, before the screen's transform
	std::array<std::uint8_t, 4> color;  // RGBA, multiplied with the texture
	std::array<float, 2> uv{};
};

// Where the shaders take a vertex's fields (shaders/color.vert).
inline constexpr std::uint32_t kPositionInput = 0, kColorInput = 1, kUvInput = 2;
inline constexpr std::size_t kTriangleCorners = 3;
inline constexpr std::uint32_t kMaxTextureSide = 4096;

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
	// The DS's polygon ID, 0-63, which edge marking compares (EdgeMarking). A pixel that is not opaque keeps the ID
	// beneath.
	std::uint8_t polygonId = 0;
	bool operator==(const Material &) const = default;
};

// Indices first to first + count of the scene are drawn with the material.
struct Batch {
	std::uint32_t first = 0;
	std::uint32_t count = 0;
	Material material;
};

// The DS's edge marking: a pixel whose polygon ID differs from a neighbour's (up, down, left or right, a DS pixel
// away) that is farther takes the color of its ID's group of 8, mixed half and half with that neighbour's color as the
// DS's antialiasing mixes it with the color behind; the clear color counts as ID `clearId`, farthest.
inline constexpr std::size_t kEdgeColors = 8, kIdsPerEdgeColor = 8;
struct EdgeMarking {
	std::array<std::array<std::uint8_t, 4>, kEdgeColors> colors{};  // RGBA, the alpha unused
	std::uint8_t clearId = 0;
	bool operator==(const EdgeMarking &) const = default;
};

// What one screen shows: batches drawn in order, with depth, over a clear color; with `edges`, edge marking after.
struct Screen {
	std::span<const Batch> batches;
	Matrix transform = kIdentity;
	std::array<float, 4> clear{0, 0, 0, 1};
	std::optional<EdgeMarking> edges{};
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
