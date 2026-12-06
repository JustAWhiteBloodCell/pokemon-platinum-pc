#pragma once

#include <optional>
#include <vector>

#include "assets/zone.h"
#include "render/renderer.h"

// A zone's scene made ready for one renderer: its images as textures, and its triangles as the renderer takes them.
// Shared by pt_zone and pt_bench.
namespace pt::apps {

class ZoneDrawing {
public:
	// The textures are the renderer's: it must outlive this, and wait for its pictures before this goes.
	[[nodiscard]] static rom::Result<ZoneDrawing> create(render::Renderer &renderer, const assets::ZoneScene &scene);

	// The scene seen through `transform`. It views this object, which must not move while it is drawn.
	render::Scene at(const render::Matrix &transform) const;

private:
	std::vector<std::optional<render::Texture>> textures_;
	std::vector<render::Vertex> vertices_;
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> batches_;
};

}  // namespace pt::apps
