#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "assets/zone.h"
#include "cache/store.h"
#include "fs/tree.h"
#include "render/renderer.h"
#include "rom/rom.h"
#include "script/state.h"

// Command 800's screen, the swirl at Spear Pillar (docs/design/field-menus.md, The swirl): a model of
// demo/title/titledemo.narc and its two animations, seen from above while the camera's field of view narrows, faded
// in from black and out to it.
namespace pt::apps {

// The frames from 800 until the script goes on.
inline constexpr std::uint32_t kSwirlFrames = 266;
// The sound the swirl starts, and the frame after 800 it starts on.
inline constexpr std::uint16_t kSwirlSound = 0x5D3;
inline constexpr std::uint32_t kSwirlSoundFrame = 76;

// What the screen shows `elapsed` frames after 800: nothing of its own before its first picture; then the model's
// animation frame, the camera's perspective angle (65536ths of a turn) and the screen's fade toward black.
struct SwirlShot {
	bool shown = false;
	std::uint32_t frame = 0;
	std::uint16_t perspective = 0;
	script::Fade fade{};
	bool operator==(const SwirlShot &) const = default;
};
[[nodiscard]] SwirlShot swirlAt(std::uint32_t elapsed);

// The camera's half field of view as the game's sine table gives it, in 4096ths: the angle to 16ths of the table.
[[nodiscard]] std::array<std::int32_t, 2> swirlSinCos(std::uint16_t perspective);

class SwirlDrawing {
	struct Made {
		explicit Made() = default;
	};

public:
	SwirlDrawing(Made, render::Renderer &renderer) : renderer_(renderer) {}
	[[nodiscard]] static rom::Result<std::unique_ptr<SwirlDrawing>> create(render::Renderer &renderer, const fs::Tree &tree,
																		  cache::Store *store);
	// The model at the shot's frame through the game's camera, on black. The fade, master brightness toward black,
	// scales the vertex colors, which the texture is multiplied with.
	[[nodiscard]] render::Scene scene(const SwirlShot &shot);

private:
	struct Part {
		std::uint32_t first = 0, count = 0, group = 0;
		std::shared_ptr<const render::Texture> texture;
		bool blend = false;
		bool seeThrough = false;  // its texture has texels neither clear nor opaque
	};
	render::Renderer &renderer_;
	std::vector<render::Vertex> vertices_, faded_;
	std::vector<std::uint32_t> indices_;
	std::vector<Part> parts_;
	std::uint32_t lastGroup_ = 0;
	std::vector<render::Batch> batches_;
};

}  // namespace pt::apps
