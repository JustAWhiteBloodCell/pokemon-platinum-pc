// PlayDrawing's grass before people's legs (docs/design/overworld-view.md, Grass over the legs).
#include <algorithm>
#include <cmath>

#include "apps/play_drawing.h"
#include "apps/play_parts.h"
#include "assets/zone.h"

namespace pt::apps {

void PlayDrawing::bringNearer(std::array<float, 3> &at) const {
	const float distance = std::hypot(camera_.offset[0], camera_.offset[1], camera_.offset[2]);
	for (std::size_t k = 0; k < 3; ++k) {
		at[k] += camera_.offset[k] / distance * kCharacterNearer;
	}
}

rom::Result<void> PlayDrawing::drawGrass(const sim::FieldState &state, const std::array<float, 3> &focus,
										 float radius) {
	const auto grassAt = [&](std::int32_t x, std::int32_t z) -> rom::Result<std::optional<Grass>> {
		constexpr std::int64_t kBehaviourMask = 0xFF;
		auto permission = tiles_->permission(state.zone, x, z);
		if (!permission) {
			return std::unexpected(permission.error());
		}
		return *permission == sim::FieldWorld::none ? std::nullopt
													: grassOn(static_cast<std::uint8_t>(*permission & kBehaviourMask));
	};
	if (auto followed = grass_.follow(state, grassAt); !followed) {
		return followed;
	}
	// The cards face the camera as it is when their frames are made.
	if (grassCamera_ != camera_.offset) {
		grassFrames_.clear();
		grassCamera_ = camera_.offset;
	}
	const convert::ViewAxes view = viewFrom(camera_.offset);
	for (const GrassCard &card : grass_.cards()) {
		const GrassLook &look = kGrassLooks[static_cast<std::size_t>(card.kind)];
		sim::Person where;
		where.x = card.tile[0], where.z = card.tile[1], where.y = card.y;
		auto at = focusOf(where);
		if (std::max(std::fabs(at[0] - focus[0]), std::fabs(at[2] - focus[2])) > radius) {
			continue;
		}
		// Brought toward the camera as people are, or it would stand behind them.
		for (std::size_t k = 0; k < at.size(); ++k) {
			at[k] += look.place[k] + view.back[k] * kCharacterNearer;
		}
		auto found = grassFrames_.find(card.kind);
		if (found == grassFrames_.end()) {
			auto scene = assets::loadPosedModel(tree_, store_, kSurfArchive, look.model, look.animations, &view);
			auto frames = scene ? framesOfGroups(*scene) : std::unexpected(scene.error());
			if (!frames || frames->empty()) {
				return std::unexpected(rom::Error{"the grass over the legs: " +
												  (frames ? std::string("no frames") : frames.error().message)});
			}
			found = grassFrames_.emplace(card.kind, std::move(*frames)).first;
		}
		const std::vector<Frame> &frames = found->second;
		addFrame(frames[std::min(card.key(state.frames), frames.size() - 1)], [&](render::Vertex v) {
			for (std::size_t k = 0; k < at.size(); ++k) {
				v.position[k] += at[k];
			}
			return v;
		}, batches_);
	}
	return {};
}

}  // namespace pt::apps
