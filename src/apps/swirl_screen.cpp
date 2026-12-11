#include "apps/swirl_screen.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

#include "apps/field_menu.h"
#include "assets/zone_camera.h"

namespace pt::apps {

namespace {

using rom::Error;
using rom::Result;

// titledemo.narc's members (field-menus.md, The swirl): the model, its texture move and its joint animation.
constexpr const char *kArchive = "demo/title/titledemo.narc";
constexpr std::uint32_t kModel = 0x10, kTextureMove = 0x11, kJoints = 0x12;

// Frames after 800: the first picture and the fade in from black (16 steps); the fade out (20 steps); a step and a
// tick of the screen are 2 frames.
constexpr std::uint32_t kFirstPicture = 11, kFadeOut = 218, kTickFrames = 2;
// The camera's last tick, as the fade out ends: it holds the angle after.
constexpr std::uint32_t kLastTick = 124;
constexpr std::uint16_t kFadeInSteps = 16, kFadeOutSteps = 20;
// The perspective angle starts at kStartAngle and falls each tick by the speed / 256; the speed falls by kSlowing a
// tick to kSlowest.
constexpr std::uint16_t kStartAngle = 0xFA4;
constexpr std::uint32_t kStartSpeed = 0x3C00, kSlowing = 0x80, kSlowest = 0x1000, kSpeedShift = 8;
// The game's camera, in 4096ths: the eye above the model, looking at its origin; the aspect, near and far planes. The
// game's near plane is 0; a sixteenth of a unit stands for it here, as a depth range needs one. Its far plane, 300,
// clips the funnel's tail in the engine's units, so the far plane here is ten times as far (field-menus.md, The swirl).
constexpr std::array<std::int32_t, 3> kEye{0, 0xA0000, 0x3C0};
constexpr std::int32_t kAspect = 0x1555, kNear = 0x100, kFar = 0x12C0000;
// The sine table's steps: the angle in 16ths of the table's 65536.
constexpr std::uint16_t kTableStep = 16;
constexpr float kOne = 4096;
// The master brightness's levels: at the last, black.
constexpr unsigned kFadeSteps = 16;
constexpr std::uint8_t kOpaque = 255;

}  // namespace

SwirlShot swirlAt(std::uint32_t elapsed) {
	SwirlShot shot;
	if (elapsed < kFirstPicture || elapsed >= kSwirlFrames) {
		return shot;
	}
	shot.shown = true;
	const std::uint32_t ticks = (elapsed - (kFirstPicture - 1)) / kTickFrames;
	shot.frame = ticks + 1;  // the animations move on a frame before each picture
	std::uint32_t angle = kStartAngle, speed = kStartSpeed;
	for (std::uint32_t t = 0; t < std::min(ticks, kLastTick); ++t) {
		angle -= std::min(angle, speed >> kSpeedShift);
		speed = std::max(speed - kSlowing, kSlowest);
	}
	shot.perspective = static_cast<std::uint16_t>(angle);
	if (elapsed < kFadeOut) {
		shot.fade = {.in = true, .steps = kFadeInSteps, .stepFrames = 1, .elapsed = elapsed - kFirstPicture};
	} else {
		shot.fade = {.steps = kFadeOutSteps, .stepFrames = 1, .elapsed = elapsed - kFadeOut};
	}
	return shot;
}

std::array<std::int32_t, 2> swirlSinCos(std::uint16_t perspective) {
	const double turn = static_cast<double>(perspective / kTableStep * kTableStep) * 2 * std::numbers::pi / 65536;
	return {static_cast<std::int32_t>(std::lround(std::sin(turn) * kOne)),
			static_cast<std::int32_t>(std::lround(std::cos(turn) * kOne))};
}

Result<std::unique_ptr<SwirlDrawing>> SwirlDrawing::create(render::Renderer &renderer, const fs::Tree &tree,
														  cache::Store *store) {
	auto out = std::make_unique<SwirlDrawing>(Made{}, renderer);
	const std::array<std::uint32_t, 2> animations{kJoints, kTextureMove};
	auto scene = assets::loadPosedModel(tree, store, kArchive, kModel, animations);
	if (!scene) {
		return std::unexpected(Error{std::string("the swirl's model: ") + scene.error().message});
	}
	std::vector<std::shared_ptr<const render::Texture>> textures;
	std::vector<bool> seeThrough;
	for (const assets::ZoneImage &picture : scene->images) {
		bool partial = false;
		for (std::size_t i = render::kAlpha; i < picture.image.rgba.size() && !partial; i += render::kRgbaBytes) {
			partial = picture.image.rgba[i] != 0 && picture.image.rgba[i] != kOpaque;
		}
		seeThrough.push_back(partial);
		auto texture = renderer.makeTexture({{picture.image.width, picture.image.height}, picture.image.rgba},
											{render::Filter::Nearest, picture.clampS && picture.clampT});
		if (!texture) {
			return std::unexpected(Error{texture.error().message});
		}
		textures.push_back(std::make_shared<const render::Texture>(std::move(*texture)));
	}
	for (const assets::ZoneVertex &v : scene->vertices) {
		out->vertices_.push_back({v.position, v.color, v.uv});
	}
	out->indices_ = scene->indices;
	for (const assets::ZoneBatch &b : scene->batches) {
		const std::uint32_t group = b.group.value_or(0);
		out->parts_.push_back({b.first, b.count, group, b.image ? textures.at(*b.image) : nullptr, b.blend,
							   b.image && seeThrough.at(*b.image)});
		out->lastGroup_ = std::max(out->lastGroup_, group);
	}
	// What its texels let through is drawn after what is behind it, as the DS draws translucent polygons last: else its
	// depth hides the parts behind (the dark ring over the wall).
	std::ranges::stable_partition(out->parts_, [](const Part &p) { return !p.seeThrough; });
	return out;
}

render::Scene SwirlDrawing::scene(const SwirlShot &shot) {
	batches_.clear();
	const std::uint32_t group = std::min(shot.frame, lastGroup_);
	for (const Part &part : parts_) {
		if (part.group == group) {
			batches_.push_back({part.first, part.count, {part.texture.get(), part.blend ? render::Blend::Mix : render::Blend::None}});
		}
	}
	const unsigned dark = fadeLevel(shot.fade);
	faded_ = vertices_;
	for (render::Vertex &v : faded_) {
		for (std::size_t k = 0; k < render::kColorChannels; ++k) {
			v.color[k] = static_cast<std::uint8_t>(v.color[k] - v.color[k] * dark / kFadeSteps);
		}
	}
	const auto [sin, cos] = swirlSinCos(shot.perspective);
	const assets::GameCamera camera{kEye, {0, 0, 0}, sin, cos, kAspect, kNear, kFar};
	return {faded_, indices_, {batches_, assets::gameView(camera), {0, 0, 0, 1}}, {}};
}

}  // namespace pt::apps
