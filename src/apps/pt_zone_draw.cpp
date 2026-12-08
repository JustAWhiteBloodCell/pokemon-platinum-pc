#include "apps/pt_zone_draw.h"

namespace pt::apps {

rom::Result<ZoneDrawing> ZoneDrawing::create(render::Renderer &renderer, const assets::ZoneScene &scene) {
	ZoneDrawing out;
	for (const assets::ZoneImage &image : scene.images) {
		// The renderer clamps both ways or neither: repeat unless the texture repeats in neither direction.
		auto texture = renderer.makeTexture(render::Picture{{image.image.width, image.image.height}, image.image.rgba},
											{render::Filter::Nearest, image.clampS && image.clampT});
		if (!texture) {
			return std::unexpected(rom::Error{texture.error().message});
		}
		out.textures_.emplace_back(std::move(*texture));
	}
	out.vertices_.reserve(scene.vertices.size());
	for (const assets::ZoneVertex &v : scene.vertices) {
		out.vertices_.push_back({v.position, v.color, v.uv});
	}
	out.indices_ = scene.indices;
	for (const assets::ZoneBatch &b : scene.batches) {
		const render::Texture *texture = b.image ? &*out.textures_[*b.image] : nullptr;
		out.batches_.push_back({b.first, b.count, {texture, b.blend ? render::Blend::Mix : render::Blend::None, b.polygonId}});
	}
	return out;
}

render::Scene ZoneDrawing::at(const render::Matrix &transform) const {
	return {vertices_, indices_, {batches_, transform, {0.25f, 0.3f, 0.35f, 1}, kFieldEdges}, {}};
}

}  // namespace pt::apps
