#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "assets/field_light.h"
#include "assets/posed_model.h"
#include "cache/store.h"
#include "fs/tree.h"
#include "render/renderer.h"
#include "rom/rom.h"

// Command 573's scene at sea (docs/re/script-commands/500-599.md, Command 573): the ship or the boat goes over the
// picture, a model of its archive with its animations under a camera that stands still. The trip's frames are
// script/sail.h's.
namespace pt::apps {

class SailDrawing {
	struct Made {
		explicit Made() = default;
	};

public:
	SailDrawing(Made, render::Renderer &renderer, const fs::Tree &tree, cache::Store *store)
		: renderer_(renderer), tree_(tree), store_(store) {}
	[[nodiscard]] static std::unique_ptr<SailDrawing> create(render::Renderer &renderer, const fs::Tree &tree,
															 cache::Store *store);
	// How its camera looks, a unit vector, for the light.
	[[nodiscard]] static std::array<float, 3> sight();
	// Trip `kind`'s picture `at` frames into the scene under the field's `light`, `dark` sixteenths toward black, as
	// master brightness has it. It views this object until the next call.
	[[nodiscard]] rom::Result<render::Scene> scene(std::uint8_t kind, std::uint16_t at, const assets::SeenLight &light,
												   std::uint8_t dark);

private:
	rom::Result<void> load(std::uint8_t kind);

	render::Renderer &renderer_;
	const fs::Tree &tree_;
	cache::Store *store_;
	std::uint8_t kind_ = 0;
	std::optional<assets::PosedModel> model_;
	std::vector<std::shared_ptr<const render::Texture>> textures_;  // by the model's images
	std::vector<render::Vertex> vertices_;
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> batches_;
};

}  // namespace pt::apps
