#include "apps/trade_screen_drawing.h"

#include <cmath>
#include <numbers>
#include <string>
#include <utility>

#include "apps/play.h"
#include "apps/trade_screen_view.h"
#include "assets/zone_camera.h"

namespace pt::apps {

namespace {

using rom::Result;

constexpr std::int32_t kEyeDistance = 300, kNear = 1, kFar = 4000;
constexpr double kTurn = 65536;
constexpr std::int32_t kAspect = 0x1555;   // 4:3 in 4096ths
constexpr float kBehind = 0.99999f;        // the picture's depth in clip space, behind the ball
constexpr float kScreenWidth = 256, kScreenHeight = 192;

std::int32_t fx(double v) { return static_cast<std::int32_t>(std::lround(v * kFx32One)); }

// Light 0 of the DS as every phase sets it: white, shining down, left and away (trade.md, The ball's light).
constexpr float kLightAxis = -296.0f / 512;
constexpr std::array<assets::Light, 4> kLights{{{{kLightAxis, kLightAxis, kLightAxis}, {31, 31, 31}}}};

// A vector turned about z, then y, then x by the ball's angles (the order that matches the game's pictures, trade.md,
// The ball).
std::array<float, 3> turned(const std::array<float, 3> &p, const TradeBall &ball) {
	const auto radians = [](std::uint16_t a) { return static_cast<float>(a * 2 * std::numbers::pi / kTurn); };
	const float ax = radians(ball.angles[0]), ay = radians(ball.angles[1]), az = radians(ball.angles[2]);
	const float x1 = p[0] * std::cos(az) - p[1] * std::sin(az), y1 = p[0] * std::sin(az) + p[1] * std::cos(az);
	const float x2 = x1 * std::cos(ay) + p[2] * std::sin(ay), z2 = -x1 * std::sin(ay) + p[2] * std::cos(ay);
	return {x2, y1 * std::cos(ax) - z2 * std::sin(ax), y1 * std::sin(ax) + z2 * std::cos(ax)};
}

// A point of the model scaled, turned, then moved to its place.
std::array<float, 3> posed(const std::array<float, 3> &p, const TradeBall &ball) {
	const float size = static_cast<float>(ball.scale) / kFx32One;
	const std::array<float, 3> t = turned({p[0] * size, p[1] * size, p[2] * size}, ball);
	const auto units = [](std::int32_t v) { return static_cast<float>(v) / kFx32One; };
	return {t[0] + units(ball.at[0]), t[1] + units(ball.at[1]), t[2] + units(ball.at[2])};
}

}  // namespace

render::Matrix tradeView(std::uint16_t tilt, std::uint16_t fov, std::uint16_t turn) {
	const double half = fov * 2 * std::numbers::pi / kTurn;
	const double eye = tilt * 2 * std::numbers::pi / kTurn, look = (tilt + turn) * 2 * std::numbers::pi / kTurn;
	assets::GameCamera camera;
	camera.eye = {0, fx(-kEyeDistance * std::sin(eye)), fx(kEyeDistance * std::cos(eye))};
	camera.target = {0, camera.eye[1] + fx(kEyeDistance * std::sin(look)),
					 camera.eye[2] - fx(kEyeDistance * std::cos(look))};
	camera.sin = fx(std::sin(half));
	camera.cos = fx(std::cos(half));
	camera.aspect = kAspect;
	camera.near = kNear * kFx32One;
	camera.far = kFar * kFx32One;
	return assets::gameView(camera);
}

Result<TradeDrawing> TradeDrawing::create(const fs::Tree &tree, cache::Store *store) {
	auto model = assets::loadPosedModel(tree, store, kTradeArchive, kTradeBallModel);
	if (!model) {
		return std::unexpected(rom::Error{std::string("the trade demo's ball: ") + model.error().message});
	}
	return TradeDrawing(std::move(*model));
}

Result<render::Scene> TradeDrawing::scene(render::Renderer &renderer, const render::Texture &picture,
										  const std::optional<TradeBall> &ball) {
	if (textures_.size() != model_.images.size()) {
		textures_.clear();
		for (const assets::ZoneImage &image : model_.images) {
			auto made = renderer.makeTexture({{image.image.width, image.image.height}, image.image.rgba},
											 {render::Filter::Nearest, image.clampS && image.clampT});
			if (!made) {
				return std::unexpected(rom::Error{"the trade demo's ball: " + made.error().message});
			}
			textures_.push_back(std::make_shared<const render::Texture>(std::move(*made)));
		}
	}
	const render::Matrix view = tradeView(ball ? ball->tilt : 0, ball ? ball->fov : kTradeFov, ball ? ball->turn : 0);
	const auto undo = inverse(view);
	if (!undo) {
		return std::unexpected(rom::Error{"the trade demo's view has no inverse"});
	}
	vertices_.clear();
	indices_.clear();
	batches_.clear();
	// The picture: from the screen's pixels to clip space (y down), behind the ball, then back through the view.
	const auto place = [&](float px, float py) {
		const std::array<float, 4> clip{px / (kScreenWidth / 2) - 1, py / (kScreenHeight / 2) - 1, kBehind, 1};
		std::array<float, 4> p{};
		for (std::size_t r = 0; r < 4; ++r) {
			for (std::size_t c = 0; c < 4; ++c) {
				p[r] += (*undo)[c * 4 + r] * clip[c];
			}
		}
		return std::array<float, 3>{p[0] / p[3], p[1] / p[3], p[2] / p[3]};
	};
	constexpr std::array<std::uint8_t, 4> white{255, 255, 255, 255};
	vertices_ = {{place(0, 0), white, {0, 0}},
				 {place(kScreenWidth, 0), white, {1, 0}},
				 {place(kScreenWidth, kScreenHeight), white, {1, 1}},
				 {place(0, kScreenHeight), white, {0, 1}}};
	indices_ = {0, 1, 2, 0, 2, 3};
	batches_.push_back({0, 6, {&picture, render::Blend::None}});
	if (ball) {
		const auto base = static_cast<std::uint32_t>(vertices_.size());
		const bool faded = ball->alpha < kBallOpaque;
		for (const assets::ZoneVertex &v : model_.vertices) {
			std::array<std::uint8_t, 4> color = v.normal == std::array<float, 3>{} ? v.color
																			: assets::lit(v, turned(v.normal, *ball), kLights);
			color[3] = static_cast<std::uint8_t>(color[3] * ball->alpha / kBallOpaque);
			vertices_.push_back({posed(v.position, *ball), color, v.uv});
		}
		const auto first = static_cast<std::uint32_t>(indices_.size());
		for (const std::uint32_t i : model_.indices) {
			indices_.push_back(base + i);
		}
		for (const assets::ZoneBatch &b : model_.batches) {
			const render::Texture *texture = b.image ? textures_.at(*b.image).get() : nullptr;
			batches_.push_back({first + b.first, b.count,
								{texture, b.blend || faded ? render::Blend::Mix : render::Blend::None}});
		}
	}
	render::Scene out{vertices_, indices_, {batches_, view, {0, 0, 0, 1}}, {}};
	return out;
}

}  // namespace pt::apps
