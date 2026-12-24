#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "apps/scratch_screen.h"
#include "apps/scratch_view.h"
#include "input/controls.h"

// Command 738's scratch cards in play (docs/design/field-menus.md, The scratch cards).
namespace pt::apps {

class Game;

using ScratchEnd = sim::scratch::Played;  // for Game::closeScratchCards

class ScratchMenu {
public:
	// One frame: opens the screen when the script's is, and steps it with the keys and the mouse, `sounds` taking its
	// sounds. Returns whether it had the frame.
	bool step(const fs::Tree &tree, const Game &game, const input::Actions &pressed, const input::Actions &held,
			  const input::Pointer &pointer, std::vector<std::uint16_t> &sounds);
	[[nodiscard]] const std::optional<ScratchScreen> &screen() const { return screen_; }
	// The screen closed since the last call: what it left, or why it could not open.
	[[nodiscard]] std::optional<rom::Result<ScratchEnd>> takeEnded();
	[[nodiscard]] render::Picture picture(const MessageArt &text, const MenuArt &menu) const;

private:
	rom::Result<void> open(const fs::Tree &tree, std::uint32_t seed);

	std::shared_ptr<const ScratchArt> art_;  // read as the screen first opens
	sim::scratch::Items items_{};
	std::optional<ScratchScreen> screen_;
	std::optional<rom::Result<ScratchEnd>> ended_;
};

}  // namespace pt::apps
