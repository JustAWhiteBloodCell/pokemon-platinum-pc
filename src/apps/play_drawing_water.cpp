#include "apps/play.h"

// The Pastoria Gym's water (field-movement.md, The Pastoria Gym).

namespace pt::apps {

namespace {

// The water is one model over the gym's block, at the block's middle in model units; its height is the level's.
constexpr std::uint32_t kWaterModel = 0xF2;
constexpr float kMiddle = 256;

}  // namespace

rom::Result<void> PlayDrawing::drawGymWater(const sim::FieldState &state) {
	if (!shownWater_) {
		return {};
	}
	if (waterZone_ != state.zone) {
		assets::ZoneOptions options;
		options.cells = false;
		options.props = {kWaterModel};
		options.poses = &poseCache_;
		auto loaded = assets::loadZone(image_, tree_, store_, state.zone, options);
		if (!loaded) {
			return std::unexpected(rom::Error{"the water in zone " + std::to_string(state.zone) + ": " + loaded.error().message});
		}
		waterModel_.reset();
		if (!loaded->props.empty() && loaded->props.front().poses) {
			MoverModel model{loaded->props.front().poses, {}};
			for (const assets::ZoneImage &image : model.poses->images) {
				auto texture = textureOf(keyOf(image), image);
				if (!texture) {
					return std::unexpected(texture.error());
				}
				model.textures.push_back(std::move(*texture));
			}
			waterModel_ = std::move(model);
		}
		waterZone_ = state.zone;
	}
	if (!waterModel_) {
		return {};  // refused when loaded, with a note
	}
	const float height = static_cast<float>(*shownWater_) / 4096;
	const assets::ZonePoses::Round &round = waterModel_->poses->rounds.front();
	drawPose(*waterModel_, round.first + static_cast<std::size_t>(movedFor(state) % round.count), {kMiddle, height, kMiddle});
	return {};
}

}  // namespace pt::apps
