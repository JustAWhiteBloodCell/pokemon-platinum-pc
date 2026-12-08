#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "apps/play.h"
#include "apps/trade_screen.h"
#include "apps/trade_screen_view.h"
#include "assets/battle_art.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "render/renderer.h"

// The trade demo in play (docs/design/trade.md, In play): while 553's request lasts, the demo has the screen over the
// field, from 30 frames after 553 for its 2825 frames, its sounds and music in the cues.
namespace pt::apps {

// Frames from 553 to the demo's first frame (script::kTradeFrames: 30, the demo, then 74 back to the field).
inline constexpr std::uint16_t kTradeDemoDelay = 30;

class TradePlay {
public:
	[[nodiscard]] static rom::Result<TradePlay> create(const fs::Tree &tree);
	// Follows the game's request after its step: opens the demo on its first frame, steps it to the request's frame,
	// and closes it at its end or when the request is gone. Returns whether the demo has the screen.
	[[nodiscard]] rom::Result<bool> step(const Game &game);
	[[nodiscard]] const std::optional<TradeScreen> &screen() const { return screen_; }
	// The sequences and cries the last step started, in order.
	[[nodiscard]] const std::vector<std::uint16_t> &sounds() const { return sounds_; }
	[[nodiscard]] const std::vector<std::uint16_t> &cries() const { return cries_; }
	// The demo's picture over the whole screen while it is shown. Its texture is the renderer's, kept until the
	// picture after the one that draws it has ended; forget() lets go of it before the renderer goes.
	[[nodiscard]] rom::Result<std::span<const PlayDrawing::Overlay>> overlays(render::Renderer &renderer);
	void pictureEnded();
	void forget();

private:
	TradePlay(const fs::Tree &tree, TradeArt art, formats::Font font, MessageArt box, std::vector<formats::Message> lines,
			  std::vector<formats::Message> species)
		: tree_(&tree), art_(std::move(art)), font_(std::move(font)), box_(std::move(box)), lines_(std::move(lines)),
		  species_(std::move(species)) {}
	rom::Result<void> open(const script::TradeDemo &asked);

	const fs::Tree *tree_;
	TradeArt art_;
	formats::Font font_;
	MessageArt box_;
	std::vector<formats::Message> lines_, species_;  // banks 350 and 412
	std::optional<TradeScreen> screen_;
	std::optional<assets::PokemonSprite> given_, received_;
	MessageBuffers buffers_;
	std::vector<std::uint16_t> sounds_, cries_;
	std::optional<TradeScreen> drawn_;  // the screen the texture shows
	std::shared_ptr<const render::Texture> texture_;
	std::vector<std::shared_ptr<const render::Texture>> leaving_, gone_;
	std::vector<PlayDrawing::Overlay> overlays_;
};

}  // namespace pt::apps
