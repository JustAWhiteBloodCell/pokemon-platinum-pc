#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "formats/g2d.h"
#include "fs/tree.h"
#include "render/renderer.h"
#include "rom/rom.h"

// What is behind the Distortion World: a picture and nine sprites that turn on circles over it
// (docs/re/distortion-world.md, The backdrop).

namespace pt::apps {

// Four corners in the DS screen's pixels, from the picture's top left clockwise.
using ScreenCorners = std::array<std::array<float, 2>, 4>;

class DistortionBackdrop {
	// A key only the class can make: its factory constructs through make_unique, which needs a public constructor.
	struct Made {
		explicit Made() = default;
	};

public:
	struct Look {
		std::int32_t tile = 0;    // the player's height in the shared space, which sets how dark it is
		std::uint16_t story = 0;  // variable 0x4055, which changes zone 582's
	};
	struct Shown {
		const render::Texture *texture = nullptr;
		ScreenCorners corners{};
	};
	static constexpr std::size_t kCircles = 4, kSprites = 9, kLevels = 13;

	explicit DistortionBackdrop(Made) {}
	[[nodiscard]] static rom::Result<std::unique_ptr<DistortionBackdrop>> create(const fs::Tree &tree);
	// The pictures of this frame of `zone`, the farthest first. The textures live as long as this object.
	[[nodiscard]] rom::Result<std::vector<Shown>> shown(render::Renderer &renderer, std::uint16_t zone, const Look &look,
														std::uint64_t frame);

	// How dark, of 16: by the height, or all the way late in 582.
	[[nodiscard]] static std::size_t level(std::uint16_t zone, const Look &look);
	// Degrees a step of 2 frames, by circle from the innermost.
	[[nodiscard]] static std::array<float, kCircles> speeds(std::uint16_t zone, const Look &look);

private:
	struct Sheet {
		formats::g2d::Tiles tiles;
		formats::g2d::Cells cells;
	};
	rom::Result<void> make(render::Renderer &renderer, std::size_t level);

	formats::g2d::Screen screen_;
	formats::g2d::Tiles tiles_;
	formats::g2d::Palettes colors_, spriteColors_;
	std::vector<Sheet> sheets_;
	std::array<std::vector<render::Texture>, kLevels> made_;  // by level, when first needed: the picture, then each sheet
	std::array<float, kCircles> turned_{}, speeds_{};         // degrees since the start, and a step
	std::optional<std::uint16_t> zone_;
	std::int64_t step_ = 0;  // the last one shown
};

}  // namespace pt::apps
