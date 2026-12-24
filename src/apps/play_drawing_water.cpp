#include "apps/play.h"

// The Pastoria Gym's water (field-movement.md, The Pastoria Gym).

namespace pt::apps {

namespace {

// The water is one model over the gym's block, at the block's middle in model units; its height is the level's.
constexpr std::uint32_t kWaterModel = 0xF2;
constexpr float kMiddle = 256;

}  // namespace

rom::Result<void> PlayDrawing::drawGymWater(std::uint16_t zone) {
	if (!shownWater_) {
		return {};
	}
	if (waterZone_ != zone) {
		assets::ZoneOptions options;
		options.cells = false;
		options.props = {kWaterModel};
		auto loaded = assets::loadZone(image_, tree_, store_, zone, options);
		if (!loaded) {
			return std::unexpected(rom::Error{"the water in zone " + std::to_string(zone) + ": " + loaded.error().message});
		}
		waterFrame_.reset();
		if (!loaded->props.empty()) {
			auto frame = frameOf(loaded->props.front().scene.front(), true);
			if (!frame) {
				return std::unexpected(frame.error());
			}
			waterFrame_ = std::move(*frame);
		}
		waterZone_ = zone;
	}
	if (!waterFrame_) {
		return {};  // refused when loaded, with a note
	}
	const float height = static_cast<float>(*shownWater_) / 4096;
	addFrame(*waterFrame_, [&](render::Vertex v) {
		v.position[0] += kMiddle;
		v.position[1] += height;
		v.position[2] += kMiddle;
		return v;
	}, batches_);
	return {};
}

}  // namespace pt::apps
