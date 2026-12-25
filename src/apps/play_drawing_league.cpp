#include "apps/play.h"

#include <algorithm>

// 602's balls on the Hall of Fame machine (script-commands/600-699.md, Command 602), and 571's on a Pokémon Center's
// healing machine (script-commands/200-299.md, A Pokémon Center's commands), in the same places.

namespace pt::apps {

namespace {

// Where ball n stands from the machine, in 20.12 units (overlay 6's table at 0x022498E4): two across, three deep.
constexpr std::int32_t kAcross = 0x4800, kUp = 0xC000, kDeep = 0x4800;
constexpr std::array<std::array<std::int32_t, 3>, script::kLeagueBalls> kBallPlaces{{{-kAcross, kUp, -kDeep},
	{kAcross, kUp, -kDeep}, {-kAcross, kUp, 0}, {kAcross, kUp, 0}, {-kAcross, kUp, kDeep}, {kAcross, kUp, kDeep}}};
constexpr float kFxOne = 4096;

}  // namespace

rom::Result<void> PlayDrawing::drawLeagueBalls(std::uint16_t zone) {
	if (shownLeague_) {
		return drawBalls(zone, kLeagueMachineModel, script::leagueBallsShown(*shownLeague_), script::leagueGlowFrame(*shownLeague_));
	}
	if (shownHeal_) {
		return drawBalls(zone, kHealMachineModel, script::healBallsShown(*shownHeal_), script::healGlowFrame(*shownHeal_));
	}
	return {};
}

rom::Result<void> PlayDrawing::drawBalls(std::uint16_t zone, std::uint32_t model, std::size_t shown,
										 std::optional<std::uint16_t> glow) {
	const auto machine = std::ranges::find(sceneAnchors_, model, &assets::ZoneAnchor::model);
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
			return std::unexpected(rom::Error{"the machine's balls in zone " + std::to_string(zone) + ": " + loaded.error().message});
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
	const std::size_t poses = leagueFrames_.size() - 1;
	const std::size_t step = glow.value_or(0) / script::kLeagueGlowStep;
	const std::size_t pose = glow && step < poses ? 1 + step : 0;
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
