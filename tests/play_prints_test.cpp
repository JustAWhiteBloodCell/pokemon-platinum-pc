// The prints people leave in sand and snow (docs/design/overworld-view.md, Prints).
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "apps/play.h"
#include "apps/play_drawing.h"
#include "play.h"
#include "render/renderer.h"
#include "rom_fixture.h"

namespace pt::play_test {

namespace {

using apps::PrintGround;
using apps::Prints;
using sim::Facing;
constexpr std::uint16_t kStep = 16, kBikeStep = 6;
constexpr std::uint16_t kWalker = 0, kRider = 21;

struct Walk {
	sim::FieldState state;
	std::uint16_t look = kWalker;
	Prints prints;

	explicit Walk(std::uint16_t as) : look(as) {
		state.x = 5, state.z = 5;
		state.frames = 100;
	}
	void show(PrintGround ground) {
		const auto everywhere = [&](std::array<std::int32_t, 2>, bool) -> rom::Result<std::optional<PrintGround>> {
			return ground;
		};
		const auto makes = [](std::uint16_t of) { return of == kRider ? Prints::Makes::Bicycle : Prints::Makes::Feet; };
		PT_CHECK(prints.follow(state, look, everywhere, makes).has_value());
	}
	void step(Facing way, PrintGround ground, std::uint16_t length) {
		state.facing = way;
		state.motion = sim::Motion::Walk;
		state.length = length;
		for (state.frame = 0; state.frame < length; ++state.frame, ++state.frames) {
			show(ground);
		}
		state.x += way == Facing::Left ? -1 : way == Facing::Right ? 1 : 0;
		state.z += way == Facing::Up ? -1 : way == Facing::Down ? 1 : 0;
		state.motion = sim::Motion::Stand;
		state.frame = 0;
		show(ground);
	}
	std::vector<std::uint32_t> models() const {
		std::vector<std::uint32_t> out;
		for (const apps::Print &print : prints.all()) {
			out.push_back(print.model);
		}
		return out;
	}
};

constexpr std::array kRight{Facing::Right, Facing::Down, Facing::Left, Facing::Up, Facing::Right};
constexpr std::array kLeft{Facing::Down, Facing::Right, Facing::Up, Facing::Left, Facing::Down};

}  // namespace

void printsLeft() {
	PT_CHECK(apps::printsOn(0x21, false) == PrintGround::Sand && apps::printsOn(0xA9, false) == PrintGround::Snow);
	PT_CHECK(apps::printsOn(0xA2, false) == PrintGround::DeepSnow && !apps::printsOn(0xA4, false) && !apps::printsOn(0, false));
	PT_CHECK(apps::printsOn(0x74, false) == PrintGround::Sand && !apps::printsOn(0x74, true) && !apps::printsOn(0x75, true));
	// Whole for 34 frames, then 2 of 31 less every 2 (tools/harness/character_prints.py).
	PT_CHECK(apps::printAlpha(33) == 31 && apps::printAlpha(34) == 29 && apps::printAlpha(35) == 29);
	PT_CHECK(apps::printAlpha(63) == 1 && apps::printAlpha(64) == 0 && apps::printAlpha(1000) == 0);
	{
		// One is left as a step shows, on the tile it leaves, and goes 64 frames later.
		Walk walk(kWalker);
		walk.show(PrintGround::Sand);
		walk.step(Facing::Right, PrintGround::Sand, kStep);
		PT_CHECK(walk.prints.all() == (std::vector<apps::Print>{{62, {5, 5}, 0, 100 + apps::kStepShows}}));
		while (++walk.state.frames < 100 + apps::kStepShows + 64) {
			walk.show(PrintGround::Sand);
			PT_CHECK(walk.prints.all().size() == 1);
		}
		walk.show(PrintGround::Sand);
		PT_CHECK(walk.prints.all().empty());
	}
	// Round a square to the right and to the left: feet by their way, tracks with corners.
	const auto round = [](std::uint16_t look, PrintGround ground, const std::array<Facing, 5> &ways) {
		Walk walk(look);
		walk.show(ground);
		for (const Facing way : ways) {
			walk.step(way, ground, kBikeStep);
		}
		return walk.models();
	};
	using Models = std::vector<std::uint32_t>;
	PT_CHECK((round(kWalker, PrintGround::Sand, kRight) == Models{62, 60, 61, 59, 62}));
	PT_CHECK((round(kWalker, PrintGround::Snow, kRight) == Models{96, 94, 95, 93, 96}));
	PT_CHECK((round(kRider, PrintGround::Sand, kRight) == Models{64, 66, 68, 67, 65}));
	PT_CHECK((round(kRider, PrintGround::Sand, kLeft) == Models{63, 67, 68, 66, 65}));
	PT_CHECK((round(kRider, PrintGround::Snow, kLeft) == Models{150, 154, 155, 153, 152}));
	PT_CHECK((round(kWalker, PrintGround::DeepSnow, kRight) == Models{98, 100, 102, 101, 99}));
	{
		// A turn where they stand ends the track, and a warp takes every print.
		Walk walk(kRider);
		walk.show(PrintGround::Sand);
		walk.step(Facing::Right, PrintGround::Sand, kBikeStep);
		walk.state.motion = sim::Motion::Turn;
		walk.show(PrintGround::Sand);
		walk.step(Facing::Down, PrintGround::Sand, kBikeStep);
		PT_CHECK((walk.models() == Models{64, 63}));
		walk.state.zone = 7;
		walk.show(PrintGround::Sand);
		PT_CHECK(walk.prints.all().size() == 2);  // over the zone's edge
		walk.state.zone = 8, walk.state.x = 50;
		walk.show(PrintGround::Sand);
		PT_CHECK(walk.prints.all().empty());
	}
}

// The prints drawn: two steps right and two down on each ground.
void printsInPlay(const rom::Image &image, const apps::PlayOptions &base) {
	const auto looks = assets::readPrints(image);
	PT_CHECK(looks && looks->at(kWalker) == assets::LookPrints::Feet && looks->at(kRider) == assets::LookPrints::Bicycle);
	PT_CHECK(looks && !looks->contains(91));
	const fs::Tree tree(image);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(device.error());
	PT_CHECK(renderer.has_value());
	if (!renderer) {
		return;
	}
	struct Case {
		std::uint16_t zone;
		std::array<std::int32_t, 2> at;
		sim::Ride ride;
		std::uint16_t length;
	};
	// Sand, on foot and by bicycle, deep snow and light snow.
	for (const Case &c : {Case{250, {43, 35}, sim::Ride::Walk, kStep}, Case{250, {43, 35}, sim::Ride::Bike, kBikeStep},
						  Case{340, {308, 234}, sim::Ride::Walk, kStep}, Case{411, {118, 888}, sim::Ride::Walk, kStep}}) {
		apps::PlayOptions options = base;
		options.zone = c.zone;
		options.at = c.at;
		auto game = apps::Game::create(image, options);
		auto drawing = apps::PlayDrawing::create(*renderer, image, tree, nullptr, options);
		PT_CHECK(game.has_value() && drawing.has_value());
		if (!game || !drawing) {
			return;
		}
		sim::FieldState state = (*game)->state();
		state.ride = c.ride;
		state.people.clear();
		state.length = c.length;
		const auto show = [&] {
			auto scene = (*drawing)->at(state, 4.0f / 3);
			PT_CHECK(scene.has_value());
			++state.frames;
		};
		show();
		for (const Facing way : {Facing::Right, Facing::Down}) {
			for (int step = 0; step < 2; ++step) {
				state.facing = way;
				state.motion = sim::Motion::Walk;
				for (state.frame = 1; state.frame < c.length; ++state.frame) {
					show();
				}
				state.x += way == Facing::Right ? 1 : 0;
				state.z += way == Facing::Down ? 1 : 0;
				state.motion = sim::Motion::Stand, state.frame = 0;
				show();
			}
		}
		PT_CHECK((*drawing)->prints().size() == 4);
	}
}

}  // namespace pt::play_test
