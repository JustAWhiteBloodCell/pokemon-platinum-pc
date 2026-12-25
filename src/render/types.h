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

// How a color is combined with what is already drawn: in its place, mixed with it by the color's alpha, or added to it
// by that alpha, up to white.
enum class Blend { None, Mix, Add };
inline constexpr std::size_t kBlends = 3;

struct Material {
	const Texture *texture = nullptr;  // none: plain vertex colors. Made by the renderer that draws the scene.
	Blend blend = Blend::None;
	// The DS's polygon ID, 0-63, which edge marking compares (EdgeMarking). A pixel that is not opaque keeps the ID
	// beneath.
	std::uint8_t polygonId = 0;
	bool fogged = false;  // the screen's Fog covers it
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

// The DS's fog, mixed over the picture by each pixel's depth, and over an edge and what is behind it before those mix
// (EdgeMarking): its thickness, in 128ths, is
// `density[i]` at depth offset + (i + 1) (0x400 >> slope), in 32767ths of the depth, between two entries in proportion,
// and the first or the last beyond them; an entry of 127 is 128. An opaque pixel has fog if its material is `fogged`. One
// that is not opaque takes the fog off the pixel beneath unless it is fogged too. The clear color has none.
//
// The fog has an alpha too, of 31: a pixel's own, which is 31, goes to the fog's by the same thickness, and what is
// `under` the picture (Screen) shows through by what is missing. With kFogOpaque nothing does.
inline constexpr std::size_t kFogEntries = 32;
inline constexpr std::uint8_t kFogOpaque = 31;
struct Fog {
	std::array<std::uint8_t, kFogEntries> density{};  // 0-127
	std::uint16_t offset = 0;                         // 0-0x7FFF
	std::uint8_t slope = 0;                           // 0-10
	std::array<std::uint8_t, 4> color{};              // RGBA, the alpha unused
	std::uint8_t alpha = kFogOpaque;                  // 0-31
	bool operator==(const Fog &) const = default;
};

// The finished picture moved sideways in bands of `lines` DS lines, the uppermost to the right and the next to the left
// by turns, by `pixels` DS pixels. What is `under` the picture (Screen) shows at the sides it leaves.
struct Shake {
	std::uint8_t lines = 0;
	std::uint8_t pixels = 0;
	bool operator==(const Shake &) const = default;
};

// What one screen shows: batches drawn in order, with depth, over a clear color; then edge marking and fog, if any; then
// the batches `over` them in order, without depth, as the DS lays its flat pictures over the 3D one. `under` are those of
// `batches` that the DS shows on a layer beneath the 3D one: they are drawn again, over the clear color, only for a fog
// that lets them through and for a shake.
struct Screen {
	std::span<const Batch> batches;
	Matrix transform = kIdentity;
	std::array<float, 4> clear{0, 0, 0, 1};
	std::optional<EdgeMarking> edges{};
	std::optional<Fog> fog{};
	std::span<const Batch> over{};
	std::span<const Batch> under{};
	Shake shake{};
};

// The triangles are sent to the device for each picture. With Layout::One only main is drawn.
struct Scene {
	std::span<const Vertex> vertices;
	std::span<const std::uint32_t> indices;  // triangles
	Screen main;
	Screen other;
};

// Whether anything is done to the picture once the batches are drawn.
[[nodiscard]] constexpr bool isShaken(const Screen &screen) { return screen.shake.lines != 0 && screen.shake.pixels != 0; }
[[nodiscard]] constexpr bool isFinished(const Screen &screen) { return screen.edges || screen.fog || isShaken(screen); }
// Whether that lays the picture over what is under it.
[[nodiscard]] constexpr bool isLaidOver(const Screen &screen) {
	return isShaken(screen) || (screen.fog && screen.fog->alpha < kFogOpaque);
}
[[nodiscard]] constexpr bool hasOver(const Scene &scene, Layout layout) {
	return !scene.main.over.empty() || (layout == Layout::Both && !scene.other.over.empty());
}
[[nodiscard]] constexpr bool hasFog(const Scene &scene, Layout layout) {
	return scene.main.fog || (layout == Layout::Both && scene.other.fog);
}
// As the shaders of that pass take them: a color with red in the low byte, and the densities four to a word.
[[nodiscard]] constexpr std::uint32_t packed(const std::array<std::uint8_t, 4> &c) {
	return std::uint32_t{c[0]} | std::uint32_t{c[1]} << 8 | std::uint32_t{c[2]} << 16 | std::uint32_t{c[3]} << 24;
}
// The fog's, with its alpha in the high byte.
[[nodiscard]] constexpr std::uint32_t packedColor(const Fog &fog) {
	return packed({fog.color[0], fog.color[1], fog.color[2], fog.alpha});
}
[[nodiscard]] constexpr std::array<std::uint32_t, kFogEntries / 4> packedDensity(const Fog &fog) {
	std::array<std::uint32_t, kFogEntries / 4> words{};
	for (std::size_t i = 0; i < words.size(); ++i) {
		words[i] = packed({fog.density[i * 4], fog.density[i * 4 + 1], fog.density[i * 4 + 2], fog.density[i * 4 + 3]});
	}
	return words;
}

struct Picture {
	Extent extent;
	std::vector<std::uint8_t> rgba;  // first row the uppermost
};
// A Picture's pixel: red, green, blue, then alpha.
inline constexpr std::size_t kRgbaBytes = 4, kAlpha = 3, kColorChannels = 3;
inline constexpr std::uint8_t kOpaque = 255;

}  // namespace pt::render
