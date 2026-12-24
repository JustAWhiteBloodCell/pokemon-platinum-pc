#pragma once

#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "apps/legend_shot.h"
#include "apps/play_drawing.h"
#include "assets/posed_model.h"
#include "fs/tree.h"
#include "render/renderer.h"

// The Spear Pillar scene (763) as a picture: legend_shot.h's models, posed each time, under the pictures over them.
namespace pt::apps {

inline constexpr const char *kLegendArchive = "arc/demo_tengan_gra.narc";

class LegendDrawing {
	// A key only the class can make: its factory constructs through make_unique, which needs a public constructor.
	struct Made {
		explicit Made() = default;
	};

public:
	LegendDrawing(Made, render::Renderer &renderer, const fs::Tree &tree, cache::Store *store)
		: renderer_(renderer), tree_(tree), store_(store) {}
	// The renderer, tree and store must outlive this. Models load when first shown.
	[[nodiscard]] static rom::Result<std::unique_ptr<LegendDrawing>> create(render::Renderer &renderer, const fs::Tree &tree,
																		   cache::Store *store);
	// The run's picture with `overlays` over it, in the DS screen's pixels; none while the scene's picture is not up.
	// It views this object until the next call.
	[[nodiscard]] rom::Result<std::optional<render::Scene>> scene(const script::LegendRun &run, bool girl, float aspect,
																 std::span<const PlayDrawing::Overlay> overlays);
	// The scene is over: the next starts its clock anew, and its models and textures go.
	void end();
	// Textures the last picture drew may go once the picture after it ended.
	void pictureEnded() { gone_ = std::exchange(leaving_, {}); }

private:
	struct Actor {
		assets::PosedModel model;
		std::vector<std::shared_ptr<const render::Texture>> textures;  // by the model's images
	};
	rom::Result<Actor *> actor(LegendRole role, bool girl);
	rom::Result<void> add(const LegendShown &shown, bool girl);

	render::Renderer &renderer_;
	const fs::Tree &tree_;
	cache::Store *store_;
	LegendWalks walks_{};
	LegendClock clock_;
	std::array<std::optional<Actor>, static_cast<std::size_t>(LegendRole::Count)> actors_;
	std::vector<std::shared_ptr<const render::Texture>> leaving_, gone_;
	std::vector<render::Vertex> vertices_;
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> solid_, batches_;  // the opaque ones, then all
	std::vector<render::Batch> clear_;            // the ones seen through, drawn after the opaque
};

}  // namespace pt::apps
