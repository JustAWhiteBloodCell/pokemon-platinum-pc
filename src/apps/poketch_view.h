#pragma once

#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "apps/play.h"
#include "apps/play_drawing.h"
#include "apps/poketch_screen.h"
#include "fs/tree.h"
#include "render/renderer.h"

// The Pokétch in play (docs/design/poketch.md, The panel): the panel's screen over the field, stepped with the
// player's presses and drawn as an overlay; what the game keeps changes through the Game.
namespace pt::apps {

// The panel's part of a time machine's moment (time-machine.md, The moments kept).
struct PanelMemory {
	bool shown = false;
	std::uint8_t button = 0;
	Roulette roulette;
	bool operator==(const PanelMemory &) const = default;
};

class PoketchView {
public:
	// Reads the font and the names the panel shows: the apps' (bank 457) and the species' (bank 412).
	[[nodiscard]] static rom::Result<PoketchView> create(const fs::Tree &tree);

	// One picture's presses and the mouse, with the field's frame: shows, focuses and works the panel, and asks the
	// game for what it keeps and its draws. Returns whether the panel took the presses, the field then not moving.
	bool step(Game &game, const input::Actions &pressed, const input::Pointer &pointer);
	// The panel's overlay while it is shown, the Pokétch given.
	[[nodiscard]] rom::Result<std::optional<PlayDrawing::Overlay>> overlay(render::Renderer &renderer, const Game &game);
	[[nodiscard]] const PoketchScreen &screen() const { return screen_; }
	// Whether the pointer is on the panel, which lies over the field's prompts.
	[[nodiscard]] bool under(const input::Pointer &pointer, const Game &game) const;
	// Whether memory() is all of the panel that the game can feel: no key or mouse is at work on it.
	[[nodiscard]] bool resting() const { return !screen_.focused && !screen_.lastDot && !screen_.markHeld; }
	[[nodiscard]] PanelMemory memory() const { return {screen_.shown, screen_.button, screen_.roulette}; }
	// The rest of the panel, such as a memo or a sum, starts afresh.
	void remember(const PanelMemory &memory, script::watch::App app);
	// The renderer's picture ended: textures replaced before it may go. And a new renderer: drop every texture.
	void pictureEnded() { gone_ = std::exchange(leaving_, {}); }
	void forget();

	// What the panel shows of the game, from its state.
	[[nodiscard]] PoketchText text(const Game &game) const;

private:
	formats::Font font_;
	PoketchArt art_;
	MapPlaces places_;
	std::vector<std::vector<std::uint16_t>> appNames_, speciesNames_;
	PoketchScreen screen_;
	PoketchFade fade_;
	std::shared_ptr<const render::Texture> texture_;
	std::vector<std::shared_ptr<const render::Texture>> leaving_, gone_;
};

}  // namespace pt::apps
