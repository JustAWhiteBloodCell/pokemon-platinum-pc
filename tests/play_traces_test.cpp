// What feet throw up for a moment (docs/design/overworld-view.md, Dust).
#include <array>
#include <cstdint>
#include <vector>

#include "apps/play.h"
#include "apps/play_drawing.h"
#include "play.h"
#include "render/renderer.h"
#include "rom_fixture.h"

namespace pt::play_test {

namespace {

using apps::Trace;
constexpr std::uint16_t kJump = 32;
constexpr std::uint64_t kDust = apps::kTraceLooks[0].frames;

// A ledge's jump down from (5, 5) onto `behaviour`, then `after` frames of standing there.
apps::Traces jumped(std::uint8_t behaviour, std::uint64_t after) {
	apps::Traces traces;
	sim::FieldState state;
	state.x = 5, state.z = 5, state.frames = 100;
	const auto show = [&] {
		const auto everywhere = [&](std::array<std::int32_t, 2>) -> rom::Result<std::uint8_t> { return behaviour; };
		PT_CHECK(traces.follow(state, everywhere).has_value());
	};
	show();
	state.motion = sim::Motion::Jump, state.facing = sim::Facing::Down, state.length = kJump;
	for (state.frame = 1; state.frame < kJump; ++state.frame) {
		++state.frames;
		show();
		PT_CHECK(traces.all().empty());
	}
	state.motion = sim::Motion::Stand, state.frame = 0, state.z = 7;
	for (std::uint64_t k = 0; k <= after; ++k) {
		++state.frames;
		show();
	}
	return traces;
}

}  // namespace

void tracesLeft() {
	constexpr std::uint8_t kGround = 0, kTall = 0x02, kWater = 0x10, kShallow = 0x17, kMud = 0xA4, kSnow = 0xA8, kIcy = 0xA9;
	PT_CHECK(apps::dustOn(kGround, false) && apps::dustOn(kTall, false) && apps::dustOn(kIcy, false));
	PT_CHECK(!apps::dustOn(kWater, false) && !apps::dustOn(kShallow, false) && !apps::dustOn(kMud, false) &&
			 !apps::dustOn(kSnow, false));
	const auto landed = jumped(kGround, 0);
	PT_CHECK(landed.all() == (std::vector<apps::TraceLeft>{{Trace::Dust, {5, 7}, 0, 100 + kJump}}));
	PT_CHECK(jumped(kGround, kDust - 1).all().size() == 1 && jumped(kGround, kDust).all().empty());
	PT_CHECK(jumped(kMud, 0).all().empty());
}

// The dust drawn: down the ledge of tools/harness/field_ledge.py on Route 201.
void tracesInPlay(const rom::Image &image, const apps::PlayOptions &base) {
	apps::PlayOptions options = base;
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{105, 849};
	options.facing = sim::Facing::Down;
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
	constexpr int kFrames = 90;
	std::uint64_t dusty = 0;
	sim::Motion before = sim::Motion::Stand;
	for (int frame = 0; frame < kFrames; ++frame) {
		apps::Game &g = **game;
		auto scene = (*drawing)->at(g.state(), 4.0f / 3);
		PT_CHECK(scene.has_value());
		const bool isLanding = before == sim::Motion::Jump && g.state().motion != sim::Motion::Jump;
		before = g.state().motion;
		const bool hasDust = !(*drawing)->traces().empty();
		PT_CHECK(!isLanding || hasDust);
		dusty += hasDust ? 1 : 0;
		const std::int8_t down = dusty == 0 ? 1 : 0;
		PT_CHECK(g.step({.dz = down}).has_value());
	}
	PT_CHECK(dusty == kDust);
}

}  // namespace pt::play_test
