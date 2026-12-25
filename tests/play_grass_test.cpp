// The grass before people's legs (docs/design/overworld-view.md, Grass over the legs).
#include <algorithm>
#include <cstdio>

#include "apps/play.h"
#include "apps/play_drawing.h"
#include "play.h"
#include "render/renderer.h"
#include "rom_fixture.h"

namespace pt::play_test {

namespace {

using apps::Grass;
constexpr std::uint16_t kStep = 16, kRunStep = 8, kJump = 32;
constexpr std::uint16_t kRustle = apps::kGrassLooks[0].rustle, kShown = apps::kStepShows;

// Everything east of x 10 is `kind`.
apps::GrassUnderfoot::GrassAt eastOf10(Grass kind) {
	return [kind](std::int32_t x, std::int32_t) -> rom::Result<std::optional<Grass>> {
		return x > 10 ? std::optional(kind) : std::nullopt;
	};
}

sim::FieldState standingAt(std::int32_t x) {
	sim::FieldState state;
	state.x = x, state.z = 5;
	state.facing = sim::Facing::Right;
	state.frames = 100;
	return state;
}

// Frame `frame` of a step or jump to the right that `state` began.
sim::FieldState moving(sim::FieldState state, sim::Motion motion, std::uint16_t frame, std::uint16_t length) {
	state.motion = motion;
	state.frame = frame, state.length = length;
	state.frames += frame;
	return state;
}

std::vector<std::int32_t> tilesOf(const apps::GrassUnderfoot &grass) {
	std::vector<std::int32_t> out;
	for (const apps::GrassCard &card : grass.cards()) {
		out.push_back(card.tile[0]);
	}
	return out;
}

}  // namespace

void grassUnderfoot() {
	PT_CHECK(apps::grassOn(0x02) == Grass::Tall && apps::grassOn(0x03) == Grass::VeryTall);
	PT_CHECK(apps::grassOn(0xA6) == Grass::Marsh && apps::grassOn(0xA7) == Grass::Marsh && !apps::grassOn(0xA5));
	const auto tall = eastOf10(Grass::Tall);
	{
		// There from the start: the still picture, which goes when the next tile's shows.
		apps::GrassUnderfoot grass;
		sim::FieldState state = standingAt(11);
		PT_CHECK(grass.follow(state, tall).has_value() && grass.cards().size() == 1 && grass.cards()[0].still);
		PT_CHECK(grass.cards()[0].key(state.frames) == kRustle / apps::kGrassPictureEvery);
		PT_CHECK(grass.follow(moving(state, sim::Motion::Walk, kShown - 1, kStep), tall).has_value());
		PT_CHECK(tilesOf(grass) == std::vector{11});
		PT_CHECK(grass.follow(moving(state, sim::Motion::Walk, kShown, kStep), tall).has_value());
		PT_CHECK(tilesOf(grass) == std::vector{12});
		// A step back in time makes them anew.
		PT_CHECK(grass.follow(state, tall).has_value() && tilesOf(grass) == std::vector{11} && grass.cards()[0].still);
	}
	{
		// Onto grass: the rustle counts from the frame it shows, and is left behind until it ends.
		apps::GrassUnderfoot grass;
		sim::FieldState state = standingAt(10);
		PT_CHECK(grass.follow(state, tall).has_value() && grass.cards().empty());
		PT_CHECK(grass.follow(moving(state, sim::Motion::Walk, kShown, kStep), tall).has_value());
		PT_CHECK(tilesOf(grass) == std::vector{11} && !grass.cards()[0].still && grass.cards()[0].since == 100 + kShown);
		state.x = 11;
		state.frames += kStep;
		for (std::uint16_t frame = 1; frame < kStep; ++frame) {
			const sim::FieldState next = moving(state, sim::Motion::Walk, frame, kStep);
			PT_CHECK(grass.follow(next, tall).has_value());
			const bool rustling = next.frames - 100 - kShown < kRustle;
			const bool entered = frame >= kShown;
			PT_CHECK(tilesOf(grass) == (!entered ? std::vector{11} : rustling ? std::vector{11, 12} : std::vector{12}));
		}
		// Standing keeps it, on its last picture.
		state.x = 12;
		state.frames += 2 * kStep;
		PT_CHECK(grass.follow(state, tall).has_value() && tilesOf(grass) == std::vector{12});
		PT_CHECK(grass.cards()[0].key(state.frames) == kRustle / apps::kGrassPictureEvery);
	}
	for (const Grass kind : {Grass::Tall, Grass::VeryTall}) {
		// A jump over tile 10 onto grass: it starts half way, and tall grass again at the landing.
		apps::GrassUnderfoot grass;
		sim::FieldState state = standingAt(9);
		PT_CHECK(grass.follow(state, eastOf10(kind)).has_value());
		for (std::uint16_t frame = 1; frame < kJump; ++frame) {
			PT_CHECK(grass.follow(moving(state, sim::Motion::Jump, frame, kJump), eastOf10(kind)).has_value());
			PT_CHECK(grass.cards().size() == (frame >= kJump / 2 + kShown ? 1 : 0));
		}
		PT_CHECK(tilesOf(grass) == std::vector{11} && grass.cards()[0].since == state.frames + kJump / 2 + kShown);
		state.x = 11;
		state.frames += kJump;
		PT_CHECK(grass.follow(state, eastOf10(kind)).has_value());
		PT_CHECK(tilesOf(grass) == (kind == Grass::Tall ? std::vector{11, 11} : std::vector{11}));
	}
	{
		// Other people have it too, even one 434 keeps from being drawn, but not one who is gone.
		apps::GrassUnderfoot grass;
		sim::FieldState state = standingAt(10);
		state.people.resize(3);
		for (std::uint16_t k = 0; k < state.people.size(); ++k) {
			state.people[k].index = k;
			state.people[k].x = 20 + k, state.people[k].z = 5;
		}
		state.people[1].unseen = true;
		state.people[2].hidden = true;
		PT_CHECK(grass.follow(state, tall).has_value() && tilesOf(grass) == (std::vector{20, 21}));
		state.people.erase(state.people.begin());
		PT_CHECK(grass.follow(state, tall).has_value() && tilesOf(grass) == std::vector{21});
	}
	// A run leaves two rustling behind.
	apps::GrassUnderfoot grass;
	for (std::int32_t x = 11; x < 15; ++x) {
		sim::FieldState state = standingAt(x);
		state.frames += static_cast<std::uint64_t>(x - 11) * kRunStep;
		PT_CHECK(grass.follow(moving(state, sim::Motion::Run, kShown, kRunStep), tall).has_value());
	}
	PT_CHECK(tilesOf(grass) == (std::vector{13, 14, 15}));
}

// Play's picture on Route 201: a walk into the grass (tools/harness/character_grass.py, tall).
void grassInPlay(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kRoute = 342;
	constexpr std::int32_t kX = 115, kZ = 852;
	constexpr int kFrames = 60;
	apps::PlayOptions options = base;
	options.zone = kRoute;
	options.at = std::array<std::int32_t, 2>{kX, kZ};
	options.facing = sim::Facing::Right;
	auto game = apps::Game::create(image, options);
	const fs::Tree tree(image);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(device.error());
	PT_CHECK(game.has_value() && renderer.has_value());
	if (!game || !renderer) {
		return;
	}
	auto drawing = apps::PlayDrawing::create(*renderer, image, tree, nullptr, options);
	PT_CHECK(drawing.has_value());
	if (!drawing) {
		return;
	}
	apps::Game &g = **game;
	const auto own = [&] {
		return std::ranges::count((*drawing)->grass(), apps::GrassUnderfoot::kPlayer, &apps::GrassCard::person);
	};
	std::ptrdiff_t most = 0;
	for (int frame = 0; frame < kFrames; ++frame) {
		auto scene = (*drawing)->at(g.state(), 4.0f / 3);
		PT_CHECK(scene.has_value());
		if (!scene) {
			std::fprintf(stderr, "play_test: the grass: %s\n", scene.error().message.c_str());
			return;
		}
		PT_CHECK((own() > 0) == (g.state().x > kX || g.state().frame >= kShown));
		most = std::max(most, own());
		auto picture = renderer->render(*scene);
		PT_CHECK(picture.has_value());
		PT_CHECK(g.step({.dx = 1}).has_value());
	}
	PT_CHECK(most == 2);
}

}  // namespace pt::play_test
