// PlayDrawing's traces of feet that last a moment (docs/design/overworld-view.md, Dust).
#include <algorithm>
#include <cmath>

#include "apps/play_drawing.h"
#include "apps/play_parts.h"
#include "assets/zone.h"

namespace pt::apps {

rom::Result<void> PlayDrawing::drawTraces(const sim::FieldState &state, const std::array<float, 3> &focus, float radius) {
	const auto behaviourAt = [&](std::array<std::int32_t, 2> tile) -> rom::Result<std::uint8_t> {
		constexpr std::int64_t kBehaviourMask = 0xFF;
		auto permission = tiles_->permission(state.zone, tile[0], tile[1]);
		if (!permission) {
			return std::unexpected(permission.error());
		}
		return static_cast<std::uint8_t>(*permission == sim::FieldWorld::none ? 0 : *permission & kBehaviourMask);
	};
	if (auto followed = traces_.follow(state, behaviourAt); !followed) {
		return followed;
	}
	// Those that stand face the camera as it is when their frames are made.
	if (traceCamera_ != camera_.offset) {
		traceFrames_.clear();
		traceCamera_ = camera_.offset;
	}
	const convert::ViewAxes view = viewFrom(camera_.offset);
	for (const TraceLeft &trace : traces_.all()) {
		const TraceLook &look = kTraceLooks[static_cast<std::size_t>(trace.kind)];
		sim::Person where;
		where.x = trace.tile[0], where.z = trace.tile[1], where.y = trace.y;
		auto at = focusOf(where);
		if (std::max(std::fabs(at[0] - focus[0]), std::fabs(at[2] - focus[2])) > radius) {
			continue;
		}
		for (std::size_t k = 0; k < at.size(); ++k) {
			at[k] += look.place[k] + view.back[k] * look.nearer;
		}
		auto found = traceFrames_.find(trace.kind);
		if (found == traceFrames_.end()) {
			auto scene = assets::loadPosedModel(tree_, store_, kSurfArchive, look.model, look.animations, &view);
			auto frames = scene ? framesOfGroups(*scene) : std::unexpected(scene.error());
			if (!frames || frames->empty()) {
				return std::unexpected(rom::Error{"the traces' model " + std::to_string(look.model) + ": " +
												  (frames ? std::string("no frames") : frames.error().message)});
			}
			found = traceFrames_.emplace(trace.kind, std::move(*frames)).first;
		}
		const std::vector<Frame> &frames = found->second;
		const std::size_t key = (state.frames - trace.since) / kTracePictureEvery;
		addFrame(frames[std::min(key, frames.size() - 1)], [&](render::Vertex v) {
			for (std::size_t k = 0; k < at.size(); ++k) {
				v.position[k] += at[k];
			}
			return v;
		}, batches_);
	}
	return {};
}

}  // namespace pt::apps
