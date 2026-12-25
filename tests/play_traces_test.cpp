// What feet throw up for a moment (docs/design/overworld-view.md, Dust, Rings and splashes).
#include <array>
#include <cstdint>
#include <utility>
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
// The landing is in zone `zone`; the jump begins in 0.
apps::Traces jumped(std::uint8_t behaviour, std::uint64_t after, std::uint16_t zone = 0) {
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
	state.motion = sim::Motion::Stand, state.frame = 0, state.z = 7, state.zone = zone;
	for (std::uint64_t k = 0; k <= after; ++k) {
		++state.frames;
		show();
	}
	return traces;
}

// The traces after each frame of steps to the right from x 5, each as (kind, x), over behaviours by x.
using Seen = std::vector<std::pair<Trace, std::int32_t>>;
// Each step ends in another zone when `zones`.
std::vector<Seen> walked(const std::vector<std::uint8_t> &behaviours, int steps, std::uint64_t after, bool zones = false) {
	constexpr std::int32_t kFrom = 5;
	constexpr std::uint16_t kStep = 16;
	apps::Traces traces;
	sim::FieldState state;
	state.x = kFrom, state.z = 5, state.frames = 100;
	std::vector<Seen> out;
	const auto show = [&] {
		const auto at = [&](std::array<std::int32_t, 2> tile) -> rom::Result<std::uint8_t> {
			return behaviours.at(static_cast<std::size_t>(tile[0] - kFrom));
		};
		PT_CHECK(traces.follow(state, at).has_value());
		Seen seen;
		for (const apps::TraceLeft &trace : traces.all()) {
			seen.emplace_back(trace.kind, trace.tile[0]);
		}
		out.push_back(seen);
		++state.frames;
	};
	show();
	state.facing = sim::Facing::Right, state.length = kStep;
	for (int step = 0; step < steps; ++step) {
		state.motion = sim::Motion::Walk;
		for (state.frame = 1; state.frame < kStep; ++state.frame) {
			show();
		}
		++state.x;
		state.zone = static_cast<std::uint16_t>(state.zone + (zones ? 1 : 0));
		state.motion = sim::Motion::Stand, state.frame = 0;
		show();
	}
	for (std::uint64_t k = 0; k < after; ++k) {
		show();
	}
	return out;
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
	PT_CHECK(jumped(kGround, 0, 9).all() == landed.all());  // over a zone's edge

	// A ring on the tile a step leaves, from the frame the step shows, and one where it ends, 24 frames each.
	constexpr std::uint8_t kPuddle = 0x16;
	constexpr std::size_t kRing = apps::kTraceLooks[1].frames, kStepEnds = 16;
	const auto rings = walked({kPuddle, kPuddle}, 1, 40);
	const std::pair left{Trace::PuddleRing, 5}, reached{Trace::PuddleRing, 6};
	PT_CHECK(rings[apps::kStepShows - 1].empty() && rings[apps::kStepShows] == Seen{left} && rings[kStepEnds - 1] == Seen{left});
	PT_CHECK(rings[kStepEnds] == (Seen{left, reached}) && rings[apps::kStepShows + kRing] == Seen{reached});
	PT_CHECK(rings[kStepEnds + kRing - 1] == Seen{reached} && rings[kStepEnds + kRing].empty());
	PT_CHECK(walked({kPuddle, kPuddle}, 1, 40, true) == rings);
	PT_CHECK((walked({kMud, kGround}, 1, 0)[kStepEnds] == Seen{{Trace::MudRing, 5}}));
	PT_CHECK((walked({kGround, kMud}, 1, 0)[kStepEnds] == Seen{{Trace::MudRing, 6}}));
	// One splash from the frame the step into shallow water shows to the frame the step out of it does.
	PT_CHECK(walked({kGround, kShallow, kShallow, kGround}, 3, 0, true) == walked({kGround, kShallow, kShallow, kGround}, 3, 0));
	const auto splash = walked({kGround, kShallow, kShallow, kGround}, 3, 0);
	PT_CHECK(splash[apps::kStepShows - 1].empty() && splash[apps::kStepShows].size() == 1);
	PT_CHECK(splash[2 * kStepEnds + 1] == splash[apps::kStepShows] && splash[2 * kStepEnds + apps::kStepShows].empty());
	PT_CHECK(splash[apps::kStepShows][0].first == Trace::Splash);
	PT_CHECK(walked({kShallow}, 0, 100).back().size() == 1);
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

// The rings and the splash drawn: a step right on each.
void watersInPlay(const rom::Image &image, const apps::PlayOptions &base) {
	const fs::Tree tree(image);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(device.error());
	PT_CHECK(renderer.has_value());
	if (!renderer) {
		return;
	}
	struct Case {
		Trace kind;
		std::uint16_t zone;
		std::array<std::int32_t, 2> at;
	};
	for (const Case &c : {Case{Trace::PuddleRing, 313, {10, 8}}, Case{Trace::MudRing, 371, {544, 855}},
						  Case{Trace::PuddleRing, 261, {17, 12}}, Case{Trace::Splash, 373, {685, 856}}}) {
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
		state.people.clear();
		state.facing = sim::Facing::Right;
		state.length = 16;
		constexpr std::uint16_t kFrames = 40;
		for (std::uint16_t frame = 0; frame < kFrames; ++frame) {
			const bool isStep = frame > 0 && frame < state.length;
			state.motion = isStep ? sim::Motion::Walk : sim::Motion::Stand;
			state.frame = isStep ? frame : std::uint16_t{0};
			state.x = c.at[0] + (frame >= state.length ? 1 : 0);
			auto scene = (*drawing)->at(state, 4.0f / 3);
			PT_CHECK(scene.has_value());
			const auto &traces = (*drawing)->traces();
			PT_CHECK((c.kind == Trace::Splash || frame >= apps::kStepShows) == !traces.empty());
			PT_CHECK(traces.empty() || traces.front().kind == c.kind);
			++state.frames;
		}
	}
}

}  // namespace pt::play_test
