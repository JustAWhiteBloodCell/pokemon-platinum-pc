#pragma once

#include <optional>
#include <vector>

#include "assets/zone.h"
#include "render/renderer.h"

// A zone's scene made ready for one renderer: its images as textures, and its triangles as the renderer takes them.
// Shared by pt_zone and pt_bench.
namespace pt::apps {

// The field's edge marking (overworld-view.md, Edge marking): DISP3DCNT 0x39 with every edge color 0x1084, which is
// (4, 4, 4) in 5 bits, read in the harness on Route 201.
inline constexpr std::uint8_t kFieldEdge = 4 << 3 | 4 >> 2;
inline constexpr render::EdgeMarking kFieldEdges{[] {
	std::array<std::array<std::uint8_t, 4>, render::kEdgeColors> colors{};
	colors.fill({kFieldEdge, kFieldEdge, kFieldEdge, render::kOpaque});
	return colors;
}()};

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
