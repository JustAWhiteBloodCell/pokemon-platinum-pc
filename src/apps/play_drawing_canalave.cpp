#include "apps/play_drawing.h"
#include "apps/play_parts.h"
#include "assets/zone.h"

// The Canalave Gym's floors and lifts (docs/re/map-blocks.md, What is drawn) and the Great Marsh's tram
// (docs/re/script-commands/500-599.md, Command 527).

namespace pt::apps {

rom::Result<void> PlayDrawing::drawGymModels(std::uint16_t zone) {
	if (shownModels_.empty()) {
		return {};
	}
	if (gymModelZone_ != zone) {
		gymModelFrames_.clear();
		gymModelZone_ = zone;
	}
	for (const sim::map_block::GymModel &shown : shownModels_) {
		auto found = gymModelFrames_.find(shown.model);
		if (found == gymModelFrames_.end()) {
			assets::ZoneOptions options;
			options.cells = false;
			options.props = {shown.model};
			auto loaded = assets::loadZone(image_, tree_, store_, zone, options);
			if (!loaded) {
				return std::unexpected(rom::Error{"model " + std::to_string(shown.model) + " in zone " +
												  std::to_string(zone) + ": " + loaded.error().message});
			}
			Frame made;  // empty when refused, with a note
			if (!loaded->props.empty()) {
				auto frame = frameOf(loaded->props.front().scene.front(), true);
				if (!frame) {
					return std::unexpected(frame.error());
				}
				made = std::move(*frame);
				made.litBy = LitBy::Own;  // field-light.md, The row's colors
			}
			found = gymModelFrames_.emplace(shown.model, std::move(made)).first;
		}
		const auto at = parts::units(shown.at);
		addFrame(found->second, [&](render::Vertex v) {
			for (std::size_t k = 0; k < at.size(); ++k) {
				v.position[k] += at[k];
			}
			return v;
		}, batches_);
	}
	return {};
}

}  // namespace pt::apps
