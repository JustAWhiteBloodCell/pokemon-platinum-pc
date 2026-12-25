// PlayDrawing's prints in sand and snow (docs/design/overworld-view.md, Prints).
#include <algorithm>
#include <cmath>

#include "apps/play_drawing.h"
#include "apps/play_parts.h"

namespace pt::apps {

namespace {

// Of the model, from the place of someone on its tile, in units: where the game's prints are on the screen.
constexpr std::array<float, 3> kPrintPlace{-0.5f, 0, 5.5f};
// The models lie 2 or 3 units over the ground, which is over the shadows. Each is moved along the line of sight, so to
// the same place on the screen, until it is this far over the ground: before that, and behind the shadows.
constexpr float kPrintAbove = 1;

}  // namespace

rom::Result<void> PlayDrawing::drawPrints(const sim::FieldState &state, const std::array<float, 3> &focus, float radius) {
	const auto groundAt = [&](std::array<std::int32_t, 2> tile, bool onBridge) -> rom::Result<std::optional<PrintGround>> {
		constexpr std::int64_t kBehaviourMask = 0xFF;
		auto permission = tiles_->permission(state.zone, tile[0], tile[1]);
		if (!permission) {
			return std::unexpected(permission.error());
		}
		return *permission == sim::FieldWorld::none
				   ? std::nullopt
				   : printsOn(static_cast<std::uint8_t>(*permission & kBehaviourMask), onBridge);
	};
	const auto makesOf = [&](std::uint16_t look) {
		const auto found = printLooks_.find(look);
		return found == printLooks_.end() ? Prints::Makes::None
			   : found->second == assets::LookPrints::Feet ? Prints::Makes::Feet
														   : Prints::Makes::Bicycle;
	};
	const std::uint16_t look = state.ride == sim::Ride::Bike && bikeLook_ ? *bikeLook_ : playerLook_;
	if (auto followed = prints_.follow(state, look, groundAt, makesOf); !followed) {
		return followed;
	}
	const float away = std::hypot(camera_.offset[0], camera_.offset[1], camera_.offset[2]);
	for (const Print &print : prints_.all()) {
		sim::Person where;
		where.x = print.tile[0], where.z = print.tile[1], where.y = print.y;
		auto at = focusOf(where);
		if (std::max(std::fabs(at[0] - focus[0]), std::fabs(at[2] - focus[2])) > radius) {
			continue;
		}
		auto frame = effectFrame(print.model, {}, 0);
		if (!frame) {
			return std::unexpected(frame.error());
		}
		for (std::size_t k = 0; k < at.size(); ++k) {
			at[k] += kPrintPlace[k];
		}
		constexpr int kOpaque = 31, kFull = 255;
		const auto alpha = static_cast<std::uint8_t>(printAlpha(state.frames - print.since) * kFull / kOpaque);
		addFrame(**frame, [&](render::Vertex v) {
			const float down = (kPrintAbove - v.position[1]) / (camera_.offset[1] / away);
			for (std::size_t k = 0; k < at.size(); ++k) {
				v.position[k] += at[k] + camera_.offset[k] / away * down;
			}
			v.color[3] = alpha;
			return v;
		}, batches_);
	}
	return {};
}

}  // namespace pt::apps
