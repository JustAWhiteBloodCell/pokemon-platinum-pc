#include "apps/legend_drawing.h"

#include <algorithm>
#include <cmath>

#include "apps/play_message.h"

namespace pt::apps {

namespace {

// The scene's two lights (0x021D47A0's, `likely`): the first straight, the other by its raw direction.
constexpr float kDown = 0.70710678f;
constexpr std::array<assets::Light, 4> kLights{{{{0, -kDown, -kDown}, {31, 31, 31}},
												{{-0.49886f, -0.86636f, 0.02686f}, {23, 23, 25}}}};

// The edge colors overlay 100 sets: the first group's darker than the rest.
constexpr render::EdgeMarking edges() {
	render::EdgeMarking out;
	constexpr std::uint8_t kDark = 16, kGrey = 82;  // 2 and 10 of 31
	out.colors.fill({kGrey, kGrey, kGrey, render::kOpaque});
	out.colors[0] = {kDark, kDark, kDark, render::kOpaque};
	return out;
}

}  // namespace

rom::Result<std::unique_ptr<LegendDrawing>> LegendDrawing::create(render::Renderer &renderer, const fs::Tree &tree,
																   cache::Store *store) {
	auto walks = readLegendWalks(tree.image());
	if (!walks) {
		return std::unexpected(rom::Error{"763's people: " + walks.error().message});
	}
	auto out = std::make_unique<LegendDrawing>(Made{}, renderer, tree, store);
	out->walks_ = *walks;
	return out;
}

void LegendDrawing::end() {
	for (std::optional<Actor> &a : actors_) {
		if (a) {
			leaving_.insert(leaving_.end(), a->textures.begin(), a->textures.end());
			a.reset();
		}
	}
	clock_ = {};
}

rom::Result<LegendDrawing::Actor *> LegendDrawing::actor(LegendRole role, bool girl) {
	std::optional<Actor> &kept = actors_.at(static_cast<std::size_t>(role));
	if (kept) {
		return &*kept;
	}
	LegendActor of = actorOf(role);
	if (girl && of.girl != 0) {
		of.model = of.girl;
		of.animations[0] = of.girlAnimation;
	}
	auto model = assets::PosedModel::load(tree_, store_, kLegendArchive, of.model,
										 std::span(of.animations).first(of.count));
	if (!model) {
		return std::unexpected(rom::Error{"763's scene: " + model.error().message});
	}
	kept.emplace(Actor{std::move(*model), {}});
	return &*kept;
}

rom::Result<void> LegendDrawing::add(const LegendShown &shown, bool girl) {
	auto found = actor(shown.role, girl);
	if (!found) {
		return std::unexpected(found.error());
	}
	Actor &a = **found;
	const std::vector<std::uint16_t> &lengths = a.model.frames();
	std::array<std::uint32_t, kLegendSlots> at{};
	for (std::size_t slot = 0; slot < lengths.size() && slot < at.size(); ++slot) {
		const std::uint32_t length = lengths[slot];
		at[slot] = shown.loops[slot] ? shown.frames[slot] % length : std::min(shown.frames[slot], length - 1);
	}
	auto pose = a.model.pose(std::span(at).first(lengths.size()));
	if (!pose) {
		return std::unexpected(rom::Error{"763's scene: " + pose.error().message});
	}
	for (std::size_t i = a.textures.size(); i < a.model.images().size(); ++i) {
		const assets::ZoneImage &image = a.model.images()[i];
		auto texture = renderer_.makeTexture({{image.image.width, image.image.height}, image.image.rgba},
											 {render::Filter::Nearest, image.clampS && image.clampT});
		if (!texture) {
			return std::unexpected(rom::Error{texture.error().message});
		}
		a.textures.push_back(std::make_shared<const render::Texture>(std::move(*texture)));
	}
	const auto base = static_cast<std::uint32_t>(vertices_.size());
	const auto first = static_cast<std::uint32_t>(indices_.size());
	for (const assets::ZoneVertex &v : pose->vertices) {
		render::Vertex out{{}, v.normal == std::array<float, 3>{} ? v.color : assets::lit(v, v.normal, kLights), v.uv};
		for (std::size_t k = 0; k < out.position.size(); ++k) {
			out.position[k] = v.position[k] * shown.scale[k] + shown.at[k];
		}
		vertices_.push_back(out);
	}
	for (const std::uint32_t i : pose->indices) {
		indices_.push_back(base + i);
	}
	for (const assets::ZoneBatch &b : pose->batches) {
		const render::Texture *texture = b.image ? a.textures.at(*b.image).get() : nullptr;
		(b.blend ? clear_ : solid_)
			.push_back({first + b.first, b.count, {texture, b.blend ? render::Blend::Mix : render::Blend::None, b.polygonId}});
	}
	return {};
}

rom::Result<std::optional<render::Scene>> LegendDrawing::scene(const script::LegendRun &run, bool girl, float aspect,
															  std::span<const PlayDrawing::Overlay> overlays) {
	follow(clock_, run);
	const LegendShot shot = legendShot(run, clock_, walks_);
	if (shot.shown.empty()) {
		return std::nullopt;
	}
	vertices_.clear();
	indices_.clear();
	solid_.clear();
	clear_.clear();
	for (const LegendShown &shown : shot.shown) {
		if (auto added = add(shown, girl); !added) {
			return std::unexpected(added.error());
		}
	}
	batches_ = solid_;
	batches_.insert(batches_.end(), clear_.begin(), clear_.end());
	render::Scene out{{}, {}, {{}, assets::fieldView(shot.camera, shot.target, aspect), {0, 0, 0, 1}, edges()}, {}};
	const std::size_t under = batches_.size();
	for (const PlayDrawing::Overlay &o : overlays) {
		const auto corners = overlayCorners(out.main.transform, o.at, o.size);
		if (!corners) {
			return std::unexpected(rom::Error{"763's scene: the view has no inverse"});
		}
		const auto base = static_cast<std::uint32_t>(vertices_.size());
		const auto first = static_cast<std::uint32_t>(indices_.size());
		vertices_.insert(vertices_.end(), corners->begin(), corners->end());
		for (const std::uint32_t i : kQuadCorners) {
			indices_.push_back(base + i);
		}
		batches_.push_back({first, static_cast<std::uint32_t>(kQuadCorners.size()), {o.texture, o.blend}});
	}
	out.vertices = vertices_;
	out.indices = indices_;
	const std::span<const render::Batch> all(batches_);
	out.main.batches = all.first(under);
	out.main.over = all.subspan(under);
	return out;
}

}  // namespace pt::apps
