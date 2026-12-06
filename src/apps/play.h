#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "assets/zone.h"
#include "assets/zone_camera.h"
#include "cache/store.h"
#include "fs/tree.h"
#include "render/renderer.h"
#include "rom/rom.h"
#include "sim/field.h"

// The first playable build (docs/design/play.md): the field's step, the zone drawn around the player through the
// field camera, and the player's character. Shared by pt_play and pt_bench, so that R1 measures what is played.
namespace pt::apps {

struct PlayOptions {
	std::filesystem::path rules = "scripts/field";
	std::uint16_t zone = 0;
	std::optional<std::array<std::int32_t, 2>> at;  // a tile; by default the zone's first warp
	// The player's character: its frames and the model they are drawn on, members of data/mmodel/mmodel.narc.
	std::uint32_t textures = 90, model = 421;
};

// The simulation: the field's state and its step. Knows nothing of drawing.
class Game {
public:
	[[nodiscard]] static rom::Result<std::unique_ptr<Game>> create(const rom::Image &image, const PlayOptions &options);
	Game(const Game &) = delete;
	Game &operator=(const Game &) = delete;

	// On an error the state is unchanged.
	[[nodiscard]] rom::Result<void> step(const sim::FieldInput &input);
	// The rules again from their folder; on an error the old rules stay.
	[[nodiscard]] rom::Result<void> reload();

	const sim::FieldState &state() const { return state_; }
	void setState(const sim::FieldState &state) { state_ = state; }
	const std::filesystem::path &rules() const { return rules_; }

private:
	Game(std::unique_ptr<sim::FieldWorld> world, std::filesystem::path rules) : world_(std::move(world)), rules_(std::move(rules)) {}

	std::unique_ptr<sim::FieldWorld> world_;  // before the field, which asks it
	std::optional<sim::Field> field_;
	std::filesystem::path rules_;
	sim::FieldState state_;
};

// Which of the character's frames shows the state (docs/design/play.md: the order of the frames is `likely`, the walk
// cycle a `guess`), from 0.
std::size_t characterFrame(const sim::FieldState &state);

// A fixed walk for measuring and for pictures, running: a direction held until the player bumps into something or 256
// steps have gone, then another from a fixed sequence. The same states give the same walk.
class Tour {
public:
	sim::FieldInput next(const sim::FieldState &state);

private:
	std::uint32_t seed_ = 1;
	std::uint32_t way_ = 0;
	std::uint64_t held_ = 0;
};

// The player's place in model units (a tile is 16), from sim::position.
std::array<float, 3> focusOf(const sim::FieldState &state);

// The zone around the player and the player, made ready for one renderer. The cells near the player are loaded again
// when the player has gone far from where they were loaded, or onto another grid. Drawing never changes the state.
class PlayDrawing {
public:
	// The renderer, ROM, tree and store must outlive this.
	[[nodiscard]] static rom::Result<std::unique_ptr<PlayDrawing>> create(render::Renderer &renderer, const rom::Image &image,
																		   const fs::Tree &tree, cache::Store *store,
																		   const PlayOptions &options);
	PlayDrawing(const PlayDrawing &) = delete;
	PlayDrawing &operator=(const PlayDrawing &) = delete;

	// The state's picture. It views this object until the next call.
	[[nodiscard]] rom::Result<render::Scene> at(const sim::FieldState &state, float aspect);

	std::size_t triangles() const { return zoneIndices_ / 3; }
	std::size_t loads() const { return loads_; }
	double longestLoadMs() const { return longestLoadMs_; }
	const std::vector<std::string> &notes() const { return notes_; }

	// Cells within this distance of the player are drawn; they are loaded again when the player has gone half of it.
	static constexpr float kRadius = 768;

private:
	PlayDrawing(render::Renderer &renderer, const rom::Image &image, const fs::Tree &tree, cache::Store *store)
		: renderer_(renderer), image_(image), tree_(tree), store_(store) {}

	rom::Result<void> load(std::uint16_t zone, std::array<float, 3> around);

	render::Renderer &renderer_;
	const rom::Image &image_;
	const fs::Tree &tree_;
	cache::Store *store_;
	std::unique_ptr<sim::FieldSource> grids_;
	assets::FieldCamera camera_;

	// The zone's part, then four vertices and six indices of the player's at the end.
	std::vector<std::optional<render::Texture>> zoneTextures_;
	std::vector<render::Vertex> vertices_;
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> batches_;
	std::size_t zoneVertices_ = 0, zoneIndices_ = 0;
	std::optional<std::uint16_t> grid_;
	std::array<float, 3> anchor_{};
	std::size_t loads_ = 0;
	double longestLoadMs_ = 0;
	std::vector<std::string> notes_;

	struct Frame {
		std::array<render::Vertex, 4> corners;  // at rest, about the character's feet
		std::array<std::uint32_t, 6> indices{};
		std::optional<render::Texture> texture;
	};
	std::vector<Frame> frames_;
};

}  // namespace pt::apps
