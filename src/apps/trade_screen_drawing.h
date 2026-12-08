#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "apps/trade_screen_ball.h"
#include "assets/zone.h"
#include "cache/store.h"
#include "fs/tree.h"
#include "render/renderer.h"
#include "render/types.h"

// The trade demo's scene (docs/design/trade.md, The ball): its 2D picture over the whole screen, behind the 3D ball,
// model 27 of graphic/demo_trade.narc, placed by tradeBall and seen through the demo's camera.
namespace pt::apps {

inline constexpr std::uint32_t kTradeBallModel = 27;

// The demo's camera (trade.md, The ball; The flights): from (0, 0, 300) turned `tilt` (65536ths of a turn) about x
// round the origin, toward the origin and then turned `turn` more about x in place, half the field of view `fov`,
// aspect 4:3; the clip planes 1 and 4000 (the game's near plane, 0, has no place in a projection, and its far plane,
// 1000 by the explainer's reading, would cut off the ball the game shows up to 1,311 away in phases 2 and 4).
[[nodiscard]] render::Matrix tradeView(std::uint16_t tilt, std::uint16_t fov = kTradeFov, std::uint16_t turn = 0);

class TradeDrawing {
public:
	[[nodiscard]] static rom::Result<TradeDrawing> create(const fs::Tree &tree, cache::Store *store);
	// The scene of `picture` (the screen's 256 x 192 picture, a texture of `renderer`) with the ball over it if shown.
	// The ball's textures are made in `renderer` once, until forget(). The scene views this object until the next call.
	[[nodiscard]] rom::Result<render::Scene> scene(render::Renderer &renderer, const render::Texture &picture,
												   const std::optional<TradeBall> &ball);
	// Lets go of the textures before their renderer goes.
	void forget() { textures_.clear(); }

private:
	explicit TradeDrawing(assets::ZoneScene model) : model_(std::move(model)) {}

	assets::ZoneScene model_;
	std::vector<std::shared_ptr<const render::Texture>> textures_;  // the model's images, in the renderer's
	std::vector<render::Vertex> vertices_;
	std::vector<std::uint32_t> indices_;
	std::vector<render::Batch> batches_;
};

}  // namespace pt::apps
