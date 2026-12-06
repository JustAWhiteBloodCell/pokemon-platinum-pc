#include "apps/pattern.h"

#include <algorithm>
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
		const double width = static_cast<double>(render::kDsScreen.width) / PatternView::kCells;
		const double top = render::kDsScreen.height - PatternView::kCellHeight;
		for (std::uint32_t bit = 0; bit < PatternView::kCells; ++bit) {
			const Color color = (steps >> bit & 1) != 0 ? PatternView::kLit : PatternView::kUnlit;
			quad(bit * width + 1, top + 1, (bit + 1) * width - 1, top + PatternView::kCellHeight - 1, 0.2f, color);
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

constexpr std::array<std::uint8_t, 4> kMagic{'P', 'T', 'S', 'T'};
constexpr std::uint32_t kVersion = 1;
constexpr std::size_t kSize = 4 + 4 + 8 + 4 + 4 + 4;

// FNV-1a: enough to catch damage, not meant against tampering.
std::uint32_t checksum(std::span<const std::uint8_t> bytes) {
	std::uint32_t hash = 2166136261u;
	for (const std::uint8_t byte : bytes) {
		hash = (hash ^ byte) * 16777619u;
	}
	return hash;
}

void put(std::vector<std::uint8_t> &out, std::uint64_t value, int bytes) {
	for (int i = 0; i < bytes; ++i) {
		out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
	}
}

std::uint64_t get(std::span<const std::uint8_t> bytes, std::size_t at, int count) {
	std::uint64_t value = 0;
	for (int i = 0; i < count; ++i) {
		value |= std::uint64_t{bytes[at + static_cast<std::size_t>(i)]} << (8 * i);
	}
	return value;
}

}  // namespace

PatternState step(const PatternState &state, const PatternInput &input) {
	PatternState next = state;
	++next.steps;
	next.x = std::clamp(state.x + std::clamp(input.dx, -1, 1), -kReach, kReach);
	next.y = std::clamp(state.y + std::clamp(input.dy, -1, 1), -kReach, kReach);
	return next;
}

std::vector<std::uint8_t> save(const PatternState &state) {
	std::vector<std::uint8_t> out(kMagic.begin(), kMagic.end());
	out.reserve(kSize);
	put(out, kVersion, 4);
	put(out, state.steps, 8);
	put(out, static_cast<std::uint32_t>(state.x), 4);
	put(out, static_cast<std::uint32_t>(state.y), 4);
	put(out, checksum(out), 4);
	return out;
}

std::expected<PatternState, std::string> load(std::span<const std::uint8_t> bytes) {
	if (bytes.size() != kSize) {
		return std::unexpected("a pattern state is " + std::to_string(kSize) + " bytes, this is " + std::to_string(bytes.size()));
	}
	if (!std::equal(kMagic.begin(), kMagic.end(), bytes.begin())) {
		return std::unexpected(std::string("not a pattern state"));
	}
	if (get(bytes, 4, 4) != kVersion) {
		return std::unexpected("pattern state version " + std::to_string(get(bytes, 4, 4)) + ", not " + std::to_string(kVersion));
	}
	if (get(bytes, kSize - 4, 4) != checksum(bytes.first(kSize - 4))) {
		return std::unexpected(std::string("pattern state damaged: its checksum does not match"));
	}
	PatternState state{get(bytes, 8, 8), static_cast<std::int32_t>(static_cast<std::uint32_t>(get(bytes, 16, 4))),
					   static_cast<std::int32_t>(static_cast<std::uint32_t>(get(bytes, 20, 4)))};
	if (state.x < -kReach || state.x > kReach || state.y < -kReach || state.y > kReach) {
		return std::unexpected(std::string("pattern state with the triangle out of reach"));
	}
	return state;
}

render::Picture PatternView::checker() {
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

render::Scene PatternView::scene(const PatternState &state, const render::Texture &checker) {
	const std::uint64_t steps = state.steps;
	vertices_.clear();
	indices_.clear();
	main_.clear();
	other_.clear();
	Builder build(vertices_, indices_);
	const double width = render::kDsScreen.width, height = render::kDsScreen.height;

	// Main: the checkerboard scrolls one texel every four steps.
	std::uint32_t first = build.mark();
	const auto shift = static_cast<float>(steps % 64) / 64.0f;
	build.quad(0, 0, width, height, 0.9f, {255, 255, 255, 255}, {shift, shift}, {shift + 4, shift + 3});
	main_.push_back(build.since(first, {.texture = &checker}));
	first = build.mark();
	const double angle = static_cast<double>(steps % 120) / 120 * 2 * std::numbers::pi;
	const auto base = static_cast<std::uint32_t>(vertices_.size());
	for (int corner = 0; corner < 3; ++corner) {
		const double turn = angle + corner * 2 * std::numbers::pi / 3;
		const Color color = corner == 0 ? Color{255, 0, 0, 255} : corner == 1 ? Color{0, 255, 0, 255} : Color{0, 0, 255, 255};
		const double middleX = width / 2 + state.x, middleY = height / 2 + state.y;
		vertices_.push_back({{clipX(middleX + 60 * std::cos(turn)), clipY(middleY + 60 * std::sin(turn)), 0.5f}, color});
		indices_.push_back(base + static_cast<std::uint32_t>(corner));
	}
	const double bar = static_cast<double>(steps % render::kDsScreen.width);
	build.quad(bar, 0, bar + kBarWidth, height - kCellHeight, 0.3f, kBar);
	build.counter(steps);
	main_.push_back(build.since(first, {}));

	// Other: a gradient, and a bar going down.
	first = build.mark();
	build.quad(0, 0, width, height, 0.9f, {32, 16, 96, 255}, {}, {}, {160, 48, 128, 255});
	const double row = static_cast<double>(steps % (render::kDsScreen.height - kCellHeight));
	build.quad(0, row, width, row + kBarWidth, 0.3f, kBar);
	build.counter(steps);
	other_.push_back(build.since(first, {}));

	return {vertices_, indices_, {main_, render::kIdentity, {0, 0, 0, 1}}, {other_, render::kIdentity, {0, 0, 0, 1}}};
}

}  // namespace pt::apps
