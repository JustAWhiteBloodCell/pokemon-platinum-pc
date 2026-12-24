#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "apps/evolution_screen.h"
#include "apps/evolution_view.h"
#include "apps/play.h"
#include "fs/tree.h"
#include "render/renderer.h"

// The evolution scene in play (docs/design/evolution.md): while a member evolves (sim::wild::State::evolving) the scene
// has the screen and the frame, and the field waits.
namespace pt::apps {

class EvolutionPlay {
public:
	[[nodiscard]] static rom::Result<EvolutionPlay> create(const fs::Tree &tree);
	// One frame: opens the scene when a member evolves, steps it, and has `game` do what it asks. Returns whether the
	// scene has the frame. An error ends that evolution as B would, or after the change without the moves left.
	[[nodiscard]] rom::Result<bool> step(Game &game, const input::Actions &pressed, const input::Actions &held);
	[[nodiscard]] const std::optional<EvolutionScreen> &screen() const { return screen_; }
	// The sequences and cries the last step started, and the music that holds the field's.
	[[nodiscard]] const std::vector<std::uint16_t> &sounds() const { return sounds_; }
	[[nodiscard]] const std::vector<std::uint16_t> &cries() const { return cries_; }
	[[nodiscard]] std::optional<std::uint16_t> music() const;
	// The scene's picture while it is shown. Its texture is the renderer's, kept until the
	// picture after the one that draws it has ended; forget() lets go of it before the renderer goes.
	[[nodiscard]] rom::Result<render::Scene> scene(render::Renderer &renderer);
	void pictureEnded();
	void forget();

private:
	EvolutionPlay(const fs::Tree &tree, EvolutionArt art, std::vector<formats::Message> lines,
				  std::vector<formats::Message> species, std::vector<formats::Message> moves)
		: tree_(&tree), art_(std::move(art)), lines_(std::move(lines)), species_(std::move(species)),
		  moves_(std::move(moves)) {}
	[[nodiscard]] rom::Result<void> open(const Game &game);
	[[nodiscard]] rom::Result<void> serve(Game &game);
	[[nodiscard]] EvolutionMove moveOf(const Game &game, const sim::evolution::Offer &offer) const;

	const fs::Tree *tree_;
	EvolutionArt art_;
	std::vector<formats::Message> lines_, species_, moves_;  // banks 368, 412 and 647
	std::optional<EvolutionScreen> screen_;
	std::uint16_t from_ = 0, to_ = 0;
	std::optional<MessageArt> box_;
	std::optional<assets::PokemonSprite> old_, new_;
	std::vector<std::uint16_t> sounds_, cries_;
	std::shared_ptr<const render::Texture> texture_;
	std::vector<std::shared_ptr<const render::Texture>> leaving_, gone_;
	std::vector<render::Vertex> vertices_;  // the picture over the whole screen
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> batches_;
};

}  // namespace pt::apps
