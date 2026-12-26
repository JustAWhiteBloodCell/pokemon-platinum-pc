#include "apps/play_sail.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <string>

#include "apps/pt_zone_draw.h"
#include "assets/zone_camera.h"
#include "script/state.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

// A trip's model and its animations, by the kind of 573.
struct Scenery {
	const char *archive = nullptr;
	std::uint32_t model = 0;
	std::array<std::uint32_t, 4> animations{};
	std::uint8_t count = 0;
};
constexpr const char *kShip = "arc/ship_demo.narc", *kBoat = "arc/ship_demo_pl.narc";
constexpr std::array<Scenery, script::kSailKinds> kSceneries{{
	{kShip, 2, {0, 1, 3, 4}, 4},
	{kBoat, 5, {7, 6, 4}, 3},
	{kBoat, 1, {3, 2, 0}, 3},
	{kShip, 17, {15, 16, 18, 19}, 4},
}};
constexpr std::uint16_t kFramesAPose = 2;
// The game's camera, in 4096ths: the eye, looking at the origin; half the field of view's sine and cosine; the aspect,
// near and far planes.
constexpr assets::GameCamera kCamera{{0, 2340897, 1404538}, {0, 0, 0}, 576, 4055, 0x1555, 150 << 12, 900 << 12};
constexpr unsigned kBlack = 16;  // of master brightness

}  // namespace

std::unique_ptr<SailDrawing> SailDrawing::create(render::Renderer &renderer, const fs::Tree &tree, cache::Store *store) {
	return std::make_unique<SailDrawing>(Made{}, renderer, tree, store);
}

Result<void> SailDrawing::load(std::uint8_t kind) {
	if (model_ && kind_ == kind) {
		return {};
	}
	const Scenery &of = kSceneries.at(kind);
	auto model = assets::PosedModel::load(tree_, store_, of.archive, of.model, std::span(of.animations).first(of.count));
	if (!model) {
		return std::unexpected(Error{"573's scene at sea: " + model.error().message});
	}
	model_ = std::move(*model);
	kind_ = kind;
	textures_.clear();
	return {};
}

std::array<float, 3> SailDrawing::sight() {
	std::array<float, 3> out{};
	for (std::size_t k = 0; k < out.size(); ++k) {
		out[k] = static_cast<float>(kCamera.target[k] - kCamera.eye[k]);
	}
	const float length = std::hypot(out[0], out[1], out[2]);
	for (float &part : out) {
		part /= length;
	}
	return out;
}

Result<render::Scene> SailDrawing::scene(std::uint8_t kind, std::uint16_t at, const assets::SeenLight &light,
										 std::uint8_t dark) {
	if (auto loaded = load(kind); !loaded) {
		return std::unexpected(loaded.error());
	}
	std::array<std::uint32_t, 4> frames{};
	const std::vector<std::uint16_t> &lengths = model_->frames();
	const std::size_t count = std::min(lengths.size(), frames.size());
	for (std::size_t k = 0; k < count; ++k) {
		frames[k] = std::min<std::uint32_t>((std::max<std::uint32_t>(at, 1) - 1) / kFramesAPose, lengths[k] - 1u);  // each stays on its last
	}
	auto pose = model_->pose(std::span(frames).first(count));
	if (!pose) {
		return std::unexpected(Error{"573's scene at sea: " + pose.error().message});
	}
	for (std::size_t i = textures_.size(); i < model_->images().size(); ++i) {
		const assets::ZoneImage &image = model_->images()[i];
		auto texture = renderer_.makeTexture({{image.image.width, image.image.height}, image.image.rgba},
											 {render::Filter::Nearest, image.clampS && image.clampT});
		if (!texture) {
			return std::unexpected(Error{texture.error().message});
		}
		textures_.push_back(std::make_shared<const render::Texture>(std::move(*texture)));
	}
	vertices_.clear();
	for (const assets::ZoneVertex &v : pose->vertices) {
		render::Vertex out{v.position, assets::isLit(v) ? assets::lit(v, light, !v.materialMoves) : v.color, v.uv};
		for (std::size_t k = 0; k < render::kColorChannels; ++k) {
			out.color[k] = static_cast<std::uint8_t>(out.color[k] - out.color[k] * std::min<unsigned>(dark, kBlack) / kBlack);
		}
		vertices_.push_back(out);
	}
	indices_ = pose->indices;
	batches_.clear();
	for (const bool blend : {false, true}) {  // what is seen through is drawn last
		for (const assets::ZoneBatch &b : pose->batches) {
			if (b.blend == blend) {
				batches_.push_back({b.first, b.count, {b.image ? textures_.at(*b.image).get() : nullptr,
													   blend ? render::Blend::Mix : render::Blend::None, b.polygonId}});
			}
		}
	}
	return render::Scene{vertices_, indices_, {batches_, assets::gameView(kCamera), {0, 0, 0, 1}, kFieldEdges}, {}};
}

}  // namespace pt::apps
