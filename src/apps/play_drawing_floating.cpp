#include <algorithm>
#include <cmath>

#include "apps/play_drawing.h"
#include "apps/play_parts.h"

// The Distortion World's floating floors and lifts (docs/re/distortion-world.md, Floating floors).

namespace pt::apps {

namespace {

constexpr std::uint32_t kFirstModel = 124;  // of the field effects' archive: kind 0's
constexpr std::uint16_t kTree = 22, kRock = 23;
constexpr std::array<std::uint32_t, 2> kGrowing{191, 192};  // the tree's and the rock's animations
constexpr std::uint16_t kWaterfall = 21;
constexpr std::uint32_t kFalling = 200, kWayOutTurns = 193;  // the single models' animations
constexpr int kOpaque = 31, kPlantFade = 2;                  // opacity's last step; a plant's a step
constexpr std::uint64_t kStepFrames = 2;                     // the floors move on every other frame
// How far down a floor is at each whole step of its bobbing, in model units. It moves half a step at a time.
constexpr std::array<float, 8> kDown{0, -1, -2, -4, -5, -5.5f, -5.75f, -6};
constexpr int kHalfSteps = 2 * static_cast<int>(kDown.size());

}  // namespace

rom::Result<void> PlayDrawing::drawFloating(const sim::FieldState &state, const std::array<float, 3> &focus,
											float radius) {
	if (afloatZone_ != state.zone || afloat_.size() != shownFloating_.size() || state.frames < afloatFrame_) {
		afloat_.clear();
		for (std::size_t i = 0; i < shownFloating_.size(); ++i) {
			// The game draws where each starts; here it is spread by the floor's place in the list.
			const auto spread = static_cast<int>(i * 5 % static_cast<std::size_t>(kHalfSteps));
			afloat_.push_back({shownFloating_[i].shown ? kOpaque : 0, false, spread, i % 2 == 0});
		}
		afloatZone_ = state.zone;
		afloatFrame_ = state.frames;
	}
	const std::uint64_t steps =
		std::min<std::uint64_t>(state.frames / kStepFrames - afloatFrame_ / kStepFrames, 2 * kHalfSteps);
	afloatFrame_ = state.frames;
	for (std::size_t i = 0; i < shownFloating_.size(); ++i) {
		const sim::distortion::Floating &floor = shownFloating_[i];
		Afloat &now = afloat_[i];
		const bool plant = floor.kind == kTree || floor.kind == kRock;
		const int fade = (floor.shown ? 1 : -1) * (plant ? kPlantFade : 1);
		for (std::uint64_t s = 0; s < steps; ++s) {
			now.waits = floor.slow && !now.waits;
			now.opacity = now.waits ? now.opacity : std::clamp(now.opacity + fade, 0, kOpaque);
			now.halfSteps += now.rising ? -1 : 1;
			if (now.halfSteps < 0 || now.halfSteps >= kHalfSteps) {
				now.halfSteps = std::clamp(now.halfSteps, 0, kHalfSteps - 1);
				now.rising = !now.rising;
			}
		}
		std::array<float, 3> at{};
		std::ranges::transform(floor.at, at.begin(), [](std::int32_t v) { return static_cast<float>(v); });
		if (now.opacity == 0 || std::max(std::fabs(at[0] - focus[0]), std::fabs(at[2] - focus[2])) > radius) {
			continue;
		}
		if (floor.bobs) {
			const float down = kDown[static_cast<std::size_t>(now.halfSteps / 2)];
			at[1] += floor.trodden && floor.kind == 0 ? down / 2 : down;
		}
		// A plant's growth goes with its opacity, and stays at its end.
		const std::uint32_t looping = floor.kind == kWaterfall ? kFalling : kWayOutTurns;
		auto frame = floor.loops ? effectFrame(kFirstModel + floor.kind, std::span(&looping, 1), state.frames / kStepFrames, true)
					 : plant ? effectFrame(kFirstModel + floor.kind, std::span(&kGrowing[floor.kind - kTree], 1),
									  now.opacity == kOpaque ? SIZE_MAX : static_cast<std::size_t>(now.opacity))
							 : effectFrame(kFirstModel + floor.kind, {}, 0);
		if (!frame) {
			return std::unexpected(frame.error());
		}
		const std::size_t first = batches_.size();
		addFrame(**frame, [&](render::Vertex v) {
			for (std::size_t k = 0; k < at.size(); ++k) {
				v.position[k] += at[k];
			}
			v.color[3] = static_cast<std::uint8_t>(v.color[3] * now.opacity / kOpaque);
			return v;
		}, batches_);
		if (now.opacity < kOpaque) {
			for (std::size_t b = first; b < batches_.size(); ++b) {
				batches_[b].material.blend = render::Blend::Mix;
			}
		}
	}
	return {};
}

}  // namespace pt::apps
