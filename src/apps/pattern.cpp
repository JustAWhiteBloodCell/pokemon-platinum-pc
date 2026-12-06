#include "apps/pattern.h"

#include <cmath>
#include <numbers>

namespace pt::apps {

namespace {

using Color = std::array<std::uint8_t, 4>;

// Clip coordinates of a DS pixel's edge.
float clipX(double pixel) { return static_cast<float>(pixel / render::kDsScreen.width * 2 - 1); }
float clipY(double pixel) { return static_cast<float>(pixel / render::kDsScreen.height * 2 - 1); }

class Builder {
public:
	Builder(std::vector<render::Vertex> &vertices, std::vector<std::uint32_t> &indices)
		: vertices_(vertices), indices_(indices) {}

	// From pixel (x0, y0) to (x1, y1), at depth z, with texture coordinates from uv0 to uv1.
	void quad(double x0, double y0, double x1, double y1, float z, Color color, std::array<float, 2> uv0 = {},
			  std::array<float, 2> uv1 = {}, Color lower = {}) {
		const auto base = static_cast<std::uint32_t>(vertices_.size());
		const Color bottom = lower == Color{} ? color : lower;
		vertices_.push_back({{clipX(x0), clipY(y0), z}, color, {uv0[0], uv0[1]}});
		vertices_.push_back({{clipX(x1), clipY(y0), z}, color, {uv1[0], uv0[1]}});
		vertices_.push_back({{clipX(x1), clipY(y1), z}, bottom, {uv1[0], uv1[1]}});
		vertices_.push_back({{clipX(x0), clipY(y1), z}, bottom, {uv0[0], uv1[1]}});
		for (const std::uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) {
			indices_.push_back(base + i);
		}
	}

	void counter(std::uint64_t steps) {
		const double width = static_cast<double>(render::kDsScreen.width) / Pattern::kCells;
		const double top = render::kDsScreen.height - Pattern::kCellHeight;
		for (std::uint32_t bit = 0; bit < Pattern::kCells; ++bit) {
			const Color color = (steps >> bit & 1) != 0 ? Pattern::kLit : Pattern::kUnlit;
			quad(bit * width + 1, top + 1, (bit + 1) * width - 1, top + Pattern::kCellHeight - 1, 0.2f, color);
		}
	}

	std::uint32_t mark() const { return static_cast<std::uint32_t>(indices_.size()); }

	render::Batch since(std::uint32_t first, render::Material material) const {
		return {first, mark() - first, material};
	}

private:
	std::vector<render::Vertex> &vertices_;
	std::vector<std::uint32_t> &indices_;
};

}  // namespace

render::Picture Pattern::checker() {
	constexpr std::uint32_t kSize = 16;
	render::Picture picture{{kSize, kSize}, {}};
	for (std::uint32_t y = 0; y < kSize; ++y) {
		for (std::uint32_t x = 0; x < kSize; ++x) {
			const bool dark = ((x / 4) + (y / 4)) % 2 != 0;
			const Color texel = dark ? Color{40, 48, 96, 255} : Color{200, 208, 224, 255};
			picture.rgba.insert(picture.rgba.end(), texel.begin(), texel.end());
		}
	}
	return picture;
}

render::Scene Pattern::scene(const render::Texture &checker) {
	vertices_.clear();
	indices_.clear();
	main_.clear();
	other_.clear();
	Builder build(vertices_, indices_);
	const double width = render::kDsScreen.width, height = render::kDsScreen.height;

	// Main: the checkerboard scrolls one texel every four steps.
	std::uint32_t first = build.mark();
	const auto shift = static_cast<float>(steps_ % 64) / 64.0f;
	build.quad(0, 0, width, height, 0.9f, {255, 255, 255, 255}, {shift, shift}, {shift + 4, shift + 3});
	main_.push_back(build.since(first, {.texture = &checker}));
	first = build.mark();
	const double angle = static_cast<double>(steps_ % 120) / 120 * 2 * std::numbers::pi;
	const auto base = static_cast<std::uint32_t>(vertices_.size());
	for (int corner = 0; corner < 3; ++corner) {
		const double turn = angle + corner * 2 * std::numbers::pi / 3;
		const Color color = corner == 0 ? Color{255, 0, 0, 255} : corner == 1 ? Color{0, 255, 0, 255} : Color{0, 0, 255, 255};
		vertices_.push_back({{clipX(width / 2 + 60 * std::cos(turn)), clipY(height / 2 + 60 * std::sin(turn)), 0.5f}, color});
		indices_.push_back(base + static_cast<std::uint32_t>(corner));
	}
	const double bar = static_cast<double>(steps_ % render::kDsScreen.width);
	build.quad(bar, 0, bar + kBarWidth, height - kCellHeight, 0.3f, kBar);
	build.counter(steps_);
	main_.push_back(build.since(first, {}));

	// Other: a gradient, and a bar going down.
	first = build.mark();
	build.quad(0, 0, width, height, 0.9f, {32, 16, 96, 255}, {}, {}, {160, 48, 128, 255});
	const double row = static_cast<double>(steps_ % (render::kDsScreen.height - kCellHeight));
	build.quad(0, row, width, row + kBarWidth, 0.3f, kBar);
	build.counter(steps_);
	other_.push_back(build.since(first, {}));

	return {vertices_, indices_, {main_, render::kIdentity, {0, 0, 0, 1}}, {other_, render::kIdentity, {0, 0, 0, 1}}};
}

}  // namespace pt::apps
