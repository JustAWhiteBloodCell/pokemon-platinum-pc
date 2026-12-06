#include "apps/play.h"

#include <algorithm>
#include <cmath>

namespace pt::apps {

using rom::Error;
using rom::Result;

rom::Result<std::unique_ptr<Game>> Game::create(const rom::Image &image, const PlayOptions &options) {
	auto source = sim::romFieldSource(image);
	if (!source) {
		return std::unexpected(source.error());
	}
	auto world = std::make_unique<sim::FieldWorld>(std::move(*source));
	std::array<std::int32_t, 2> at{};
	if (options.at) {
		at = *options.at;
	} else {
		// The first warp is a door or an edge the game itself puts the player on.
		auto warp = world->warp(options.zone, 0);
		if (!warp) {
			return std::unexpected(Error{"zone " + std::to_string(options.zone) + " has no warp to start on; give a tile (--at X,Z)"});
		}
		at = {warp->x, warp->z};
	}
	if (auto permission = world->permission(options.zone, at[0], at[1]); !permission) {
		return std::unexpected(permission.error());
	} else if (*permission == sim::FieldWorld::none) {
		return std::unexpected(Error{"tile " + std::to_string(at[0]) + "," + std::to_string(at[1]) + " is off zone " +
									 std::to_string(options.zone) + "'s grid"});
	}
	std::unique_ptr<Game> game(new Game(std::move(world), options.rules));
	game->state_.zone = options.zone;
	game->state_.x = at[0];
	game->state_.z = at[1];
	auto y = game->world_->height(options.zone, at[0], at[1], 0);
	if (!y) {
		return std::unexpected(y.error());
	}
	if (*y != sim::FieldWorld::noHeight) {
		game->state_.y = static_cast<std::int32_t>(*y);
	}
	if (auto loaded = game->reload(); !loaded) {
		return std::unexpected(loaded.error());
	}
	return game;
}

rom::Result<void> Game::step(const sim::FieldInput &input) {
	if (!field_) {
		return std::unexpected(Error{"no rules loaded"});
	}
	auto next = field_->step(state_, input);
	if (!next) {
		return std::unexpected(next.error());
	}
	state_ = *next;
	return {};
}

rom::Result<void> Game::reload() {
	auto field = sim::Field::load(rules_, *world_);
	if (!field) {
		return std::unexpected(field.error());
	}
	field_ = std::move(*field);
	return {};
}

std::size_t characterFrame(const sim::FieldState &state) {
	// Four frames a facing, in the order up, down, left, right; the running ones follow the walking ones (16 on).
	std::size_t group = 0;
	switch (state.facing) {
	case sim::Facing::Up: group = 0; break;
	case sim::Facing::Down: group = 1; break;
	case sim::Facing::Left: group = 2; break;
	case sim::Facing::Right: group = 3; break;
	}
	const bool running = state.motion == sim::Motion::Run;
	std::size_t within = 0;  // standing
	const bool moving = state.motion == sim::Motion::Walk || running || state.motion == sim::Motion::Bump;
	if (moving && state.length > 0 && state.frame * 2 < state.length) {
		// The first half of a step shows a foot forward, the left and right feet on alternate tiles.
		within = ((state.x + state.z) & 1) == 0 ? 1 : 3;
	}
	return (running ? 16 : 0) + group * 4 + within;
}

sim::FieldInput Tour::next(const sim::FieldState &state) {
	static constexpr std::array<std::array<std::int8_t, 2>, 4> kWays{{{0, -1}, {1, 0}, {0, 1}, {-1, 0}}};
	if ((state.motion == sim::Motion::Bump && state.frame == 0) || ++held_ >= 256) {
		seed_ = seed_ * 1103515245u + 12345u;  // a fixed sequence of turns, not the game's randomness
		way_ = (way_ + 1 + (seed_ >> 16) % 3) % 4;
		held_ = 0;
	}
	const auto &way = kWays[way_];
	return {way[0], way[1], true};
}

std::array<float, 3> focusOf(const sim::FieldState &state) {
	const auto p = sim::position(state);
	return {static_cast<float>(p[0]) / 4096, static_cast<float>(p[1]) / 4096, static_cast<float>(p[2]) / 4096};
}

rom::Result<std::unique_ptr<PlayDrawing>> PlayDrawing::create(render::Renderer &renderer, const rom::Image &image,
															  const fs::Tree &tree, cache::Store *store,
															  const PlayOptions &options) {
	std::unique_ptr<PlayDrawing> out(new PlayDrawing(renderer, image, tree, store));
	auto grids = sim::romFieldSource(image);
	if (!grids) {
		return std::unexpected(grids.error());
	}
	out->grids_ = std::move(*grids);
	auto character = assets::loadCharacter(tree, store, options.textures, options.model);
	if (!character) {
		return std::unexpected(character.error());
	}
	for (const assets::ZoneScene &scene : character->frames) {
		if (scene.vertices.size() != 4 || scene.indices.size() != 6 || scene.batches.size() != 1 || !scene.batches[0].image) {
			return std::unexpected(Error{"the character's model is not one textured quad"});
		}
		Frame frame;
		for (std::size_t i = 0; i < 4; ++i) {
			const assets::ZoneVertex &v = scene.vertices[i];
			frame.corners[i] = {v.position, v.color, v.uv};
		}
		std::ranges::copy(scene.indices, frame.indices.begin());
		const assets::ZoneImage &picture = scene.images[*scene.batches[0].image];
		auto texture = renderer.makeTexture({{picture.image.width, picture.image.height}, picture.image.rgba},
											{render::Filter::Nearest, true});
		if (!texture) {
			return std::unexpected(Error{texture.error().message});
		}
		frame.texture = std::move(*texture);
		out->frames_.push_back(std::move(frame));
	}
	return out;
}

rom::Result<void> PlayDrawing::load(std::uint16_t zone, std::array<float, 3> around) {
	const auto began = std::chrono::steady_clock::now();
	assets::ZoneOptions options;
	options.around = std::array<float, 2>{around[0], around[2]};
	options.radius = kRadius;
	auto scene = assets::loadZone(image_, tree_, store_, zone, options);
	if (!scene) {
		return std::unexpected(Error{"zone " + std::to_string(zone) + ": " + scene.error().message});
	}
	// Nothing drawn may still use the textures that go.
	if (auto waited = renderer_.wait(); !waited) {
		return std::unexpected(Error{waited.error().message});
	}
	zoneTextures_.clear();
	for (const assets::ZoneImage &image : scene->images) {
		auto texture = renderer_.makeTexture({{image.image.width, image.image.height}, image.image.rgba},
											 {render::Filter::Nearest, image.clampS && image.clampT});
		if (!texture) {
			return std::unexpected(Error{texture.error().message});
		}
		zoneTextures_.emplace_back(std::move(*texture));
	}
	vertices_.clear();
	vertices_.reserve(scene->vertices.size() + 4);
	for (const assets::ZoneVertex &v : scene->vertices) {
		vertices_.push_back({v.position, v.color, v.uv});
	}
	indices_ = std::move(scene->indices);
	zoneVertices_ = vertices_.size();
	zoneIndices_ = indices_.size();
	batches_.clear();
	for (const assets::ZoneBatch &b : scene->batches) {
		const render::Texture *texture = b.image ? &*zoneTextures_[*b.image] : nullptr;
		batches_.push_back({b.first, b.count, {texture, b.blend ? render::Blend::Mix : render::Blend::None}});
	}
	// The player's quad, drawn last.
	vertices_.resize(zoneVertices_ + 4);
	indices_.resize(zoneIndices_ + 6);
	batches_.push_back({static_cast<std::uint32_t>(zoneIndices_), 6, {nullptr, render::Blend::Mix}});
	notes_ = std::move(scene->notes);
	anchor_ = around;
	++loads_;
	longestLoadMs_ = std::max(longestLoadMs_, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count());
	return {};
}

rom::Result<render::Scene> PlayDrawing::at(const sim::FieldState &state, float aspect) {
	const auto focus = focusOf(state);
	auto grid = grids_->gridOf(state.zone);
	if (!grid) {
		return std::unexpected(grid.error());
	}
	if (grid_ != *grid || std::fabs(focus[0] - anchor_[0]) > kRadius / 2 || std::fabs(focus[2] - anchor_[2]) > kRadius / 2) {
		if (auto loaded = load(state.zone, focus); !loaded) {
			return std::unexpected(loaded.error());
		}
		grid_ = *grid;
	}
	// The character faces the camera: its quad stands on the player's feet, leaning back along the camera's up.
	const auto &o = camera_.offset;
	const float length = std::hypot(o[1], o[2]);
	const std::array<float, 3> up{0, o[2] / length, -o[1] / length};
	const Frame &frame = frames_[std::min(characterFrame(state), frames_.size() - 1)];
	for (std::size_t i = 0; i < 4; ++i) {
		render::Vertex v = frame.corners[i];
		const float x = v.position[0], y = v.position[1];
		v.position = {focus[0] + x + up[0] * y, focus[1] + up[1] * y, focus[2] + up[2] * y};
		vertices_[zoneVertices_ + i] = v;
	}
	for (std::size_t i = 0; i < 6; ++i) {
		indices_[zoneIndices_ + i] = static_cast<std::uint32_t>(zoneVertices_) + frame.indices[i];
	}
	batches_.back().material.texture = &*frame.texture;
	return render::Scene{vertices_, indices_, {batches_, assets::fieldView(camera_, focus, aspect), {0.25f, 0.3f, 0.35f, 1}}, {}};
}

}  // namespace pt::apps
