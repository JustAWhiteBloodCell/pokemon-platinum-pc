#include "apps/play.h"

#include <algorithm>

// 602's balls on the Hall of Fame machine (script-commands/600-699.md, Command 602).

namespace pt::apps {

namespace {

// Where ball n stands from the machine, in 20.12 units (overlay 6's table at 0x022498E4): two across, three deep.
constexpr std::int32_t kAcross = 0x4800, kUp = 0xC000, kDeep = 0x4800;
constexpr std::array<std::array<std::int32_t, 3>, script::kLeagueBalls> kBallPlaces{{{-kAcross, kUp, -kDeep},
	{kAcross, kUp, -kDeep}, {-kAcross, kUp, 0}, {kAcross, kUp, 0}, {-kAcross, kUp, kDeep}, {kAcross, kUp, kDeep}}};
constexpr float kFxOne = 4096;

}  // namespace

rom::Result<void> PlayDrawing::drawLeagueBalls(std::uint16_t zone) {
	if (!shownLeague_) {
		return {};
	}
	const auto machine = std::ranges::find(sceneAnchors_, kLeagueMachineModel, &assets::ZoneAnchor::model);
	const std::uint8_t shown = script::leagueBallsShown(*shownLeague_);
	if (machine == sceneAnchors_.end() || shown == 0) {
		return {};  // as in the game, no machine places none
	}
	if (leagueZone_ != zone) {
		assets::ZoneOptions options;
		options.cells = false;
		options.props = {kLeagueBallModel};
		options.posed = {kLeagueBallModel};
		auto loaded = assets::loadZone(image_, tree_, store_, zone, options);
		if (!loaded) {
			return std::unexpected(rom::Error{"602's balls in zone " + std::to_string(zone) + ": " + loaded.error().message});
		}
		leagueFrames_.clear();
		for (const assets::ZoneProp &prop : loaded->props) {
			for (const assets::ZoneScene &pose : prop.scene) {
				auto frame = frameOf(pose);
				if (!frame) {
					return std::unexpected(frame.error());
				}
				leagueFrames_.push_back(std::move(*frame));
			}
		}
		leagueZone_ = zone;
	}
	if (leagueFrames_.empty()) {
		return {};  // refused when loaded, with a note
	}
	// At rest, or frame f of its animation, a frame every script::kLeagueGlowStep, as pose 1 + f.
	const std::optional<std::uint16_t> glow = script::leagueGlowFrame(*shownLeague_);
	const std::size_t poses = leagueFrames_.size() - 1;
	const std::size_t pose = glow && poses > 0 ? 1 + std::min<std::size_t>(*glow / script::kLeagueGlowStep, poses - 1) : 0;
	const Frame &frame = leagueFrames_[pose];
	for (std::size_t n = 0; n < shown; ++n) {
		std::array<float, 3> at = machine->at;
		for (std::size_t k = 0; k < at.size(); ++k) {
			at[k] += static_cast<float>(kBallPlaces[n][k]) / kFxOne;
		}
		addFrame(frame, [&](render::Vertex v) {
			for (std::size_t k = 0; k < at.size(); ++k) {
				v.position[k] += at[k];
			}
			return v;
		}, batches_);
	}
	return {};
}

}  // namespace pt::apps
