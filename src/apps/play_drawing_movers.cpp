// The zone's models that move by themselves (docs/re/moving-models.md): lamps, fountains, screens and the like.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>

#include "apps/play_drawing.h"
#include "apps/play_parts.h"
#include "sim/field_motion.h"

namespace pt::apps {

namespace {

// Whether a box of world space, `low` to `high`, may be in the picture: not all of it past one of its sides.
bool inView(const render::Matrix &view, const std::array<float, 3> &low, const std::array<float, 3> &high) {
	constexpr unsigned kCorners = 8, kSides = 6, kAll = (1u << kSides) - 1;
	unsigned past = kAll;
	for (unsigned corner = 0; corner < kCorners; ++corner) {
		std::array<float, 4> clip{};
		for (std::size_t row = 0; row < clip.size(); ++row) {
			clip[row] = view[12 + row];
			for (std::size_t k = 0; k < low.size(); ++k) {
				clip[row] += view[4 * k + row] * ((corner >> k & 1) != 0 ? high[k] : low[k]);
			}
		}
		const auto [x, y, z, w] = clip;
		past &= (x < -w ? 1u : 0) | (x > w ? 2u : 0) | (y < -w ? 4u : 0) | (y > w ? 8u : 0) | (z < 0 ? 16u : 0) |
				(z > w ? 32u : 0);
	}
	return past == 0;
}

}  // namespace

void PlayDrawing::startField(const sim::FieldState &state, std::uint16_t grid) {
	const bool jumped = lastTile_ && std::max(std::abs(state.x - (*lastTile_)[0]), std::abs(state.z - (*lastTile_)[1])) > sim::kLeapTiles;
	if (left_ || lastGrid_ != grid || jumped || state.frames < started_) {
		started_ = state.frames;
	}
	left_ = false;
	lastGrid_ = grid;
	lastTile_ = {state.x, state.z};
}

void PlayDrawing::drawMovers(const sim::FieldState &state, const render::Matrix &view) {
	constexpr std::uint64_t kPoseFrames = 2;
	moversInView_ = 0;
	for (const Mover &mover : movers_) {
		const MoverModel &model = moverModels_[mover.model];
		const assets::ZonePoses &poses = *model.poses;
		std::array<float, 3> low = poses.scene.low, high = poses.scene.high;
		for (std::size_t k = 0; k < low.size(); ++k) {
			low[k] += mover.at[k];
			high[k] += mover.at[k];
		}
		if (!inView(view, low, high)) {
			continue;
		}
		++moversInView_;
		const auto &pose = poses.poses[(state.frames - started_) / kPoseFrames % poses.poses.size()];
		const auto base = static_cast<std::uint32_t>(vertices_.size());
		for (std::uint32_t i = pose.first; i < pose.first + pose.count; ++i) {
			const assets::ZoneVertex &v = poses.scene.vertices[i];
			const auto [x, y, z] = v.position;
			vertices_.push_back({{x + mover.at[0], y + mover.at[1], z + mover.at[2]},
								 assets::isLit(v) ? assets::lit(v, light_, light_.onZone) : v.color, v.uv});
		}
		for (const assets::ZoneBatch &b : pose.batches) {
			const auto first = static_cast<std::uint32_t>(indices_.size());
			for (std::uint32_t i = b.first; i < b.first + b.count; ++i) {
				indices_.push_back(poses.scene.indices[i] - pose.first + base);
			}
			const render::Texture *texture = b.image ? model.textures[*b.image].get() : nullptr;
			// What is not translucent goes before the zone's water, as the DS draws it.
			(b.translucent ? batches_ : reflections_)
				.push_back({first, b.count, {texture, b.blend ? render::Blend::Mix : render::Blend::None, b.polygonId, b.fogged}});
		}
	}
}

}  // namespace pt::apps
