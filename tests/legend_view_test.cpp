// Command 763's scene as a picture (apps/legend_shot.h, legend_drawing.h): what stands where at its turns, the sounds,
// and with PT_ROM every part drawn from the player's ROM; with PT_LEGEND_PICTURES the pictures written there, each named
// by its frame from 763 with A every 30 frames (tools/harness/menu_legend_draws.py's first run).
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "apps/legend_drawing.h"
#include "rom_fixture.h"
#include "sim/legend_scene.h"

namespace {

using namespace pt;
using apps::LegendRole;

// The frames before the passes that saw each message over (legend_scene_test's first run).
constexpr std::array kTaken{372, 674, 3221, 4001, 6132, 7422, 8414, 8682, 9852, 10421};
constexpr int kEnds = 11098;

// Runs the scene, `each` called with the frame, the run and the clock.
void play(auto each) {
	script::LegendRun run;
	apps::LegendClock clock;
	sim::Lcg rng{1};
	for (int f = 0; f < kEnds; ++f) {
		const auto now = sim::stepLegend(run, {}, rng, std::ranges::contains(kTaken, f));
		if (now.ended) {
			return;
		}
		apps::follow(clock, run);
		each(f, run, clock);
	}
}

const apps::LegendShown *find(const apps::LegendShot &shot, LegendRole role) {
	const auto found = std::ranges::find(shot.shown, role, &apps::LegendShown::role);
	return found == shot.shown.end() ? nullptr : &*found;
}

void turns() {
	apps::LegendWalks walks{};
	std::size_t sounds = 0;
	play([&](int f, const script::LegendRun &run, const apps::LegendClock &clock) {
		sounds += apps::legendSounds(run).size();
		const apps::LegendShot shot = apps::legendShot(run, clock, walks);
		PT_CHECK(shot.white >= 0 && shot.white <= 1 && shot.black >= 0 && shot.black <= 1);
		const auto shows = [&](LegendRole role) { return find(shot, role) != nullptr; };
		switch (f) {
		case 40:
			PT_CHECK(shot.shown.empty());
			break;
		case 300:  // the camera has closed in, and only the people stand there
			PT_CHECK(shot.target[2] == -12 && shows(LegendRole::Cyrus) && !shows(LegendRole::Dialga));
			break;
		case 2100:
			PT_CHECK(shows(LegendRole::Dialga) && shows(LegendRole::Palkia) && shows(LegendRole::Glow));
			break;
		case 3000:
			PT_CHECK(shows(LegendRole::Portal) && !shows(LegendRole::Glow) && find(shot, LegendRole::Portal)->scale[0] == 0.8f);
			break;
		case 4300:
			PT_CHECK(shows(LegendRole::Uxie) && !shows(LegendRole::Mesprit) && shot.target[1] == 25);
			break;
		case 9200:
			PT_CHECK(shows(LegendRole::Hole) && shows(LegendRole::Rising) && find(shot, LegendRole::Rising)->at[1] < -45);
			break;
		case 9612:
			PT_CHECK(shows(LegendRole::Risen) && find(shot, LegendRole::Risen)->at[1] == 0);
			break;
		case 10500:
			PT_CHECK(shows(LegendRole::Attacking) && !shows(LegendRole::Hovering));
			break;
		case 11090:
			PT_CHECK(shot.black == 1);
			break;
		default:
			break;
		}
	});
	PT_CHECK(sounds == 25);
}

// A scene loaded in its middle shows what came before as long begun.
void loaded() {
	script::LegendRun run;
	run.part = 21;
	run.frame = 700;
	apps::LegendClock clock;
	apps::follow(clock, run);
	const auto shot = apps::legendShot(run, clock, {});
	const auto *up = find(shot, LegendRole::Risen);
	PT_CHECK(up == nullptr && find(shot, LegendRole::Rising) != nullptr && shot.target[2] == -22);
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("legend_view_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(render::Error{"no device"});
	auto drawing = renderer ? apps::LegendDrawing::create(*renderer, tree, nullptr) : std::unexpected(rom::Error{"no renderer"});
	PT_CHECK(drawing.has_value());
	if (!drawing) {
		std::fprintf(stderr, "%s\n", drawing.error().message.c_str());
		return;
	}
	const char *folder = std::getenv("PT_LEGEND_PICTURES");
	const int every = folder == nullptr ? 400 : 40;
	constexpr float kAspect = 4.0f / 3;
	play([&](int f, const script::LegendRun &run, const apps::LegendClock &) {
		if (f % every != 0) {
			return;
		}
		auto scene = (*drawing)->scene(run, false, kAspect, {});
		PT_CHECK(scene.has_value());
		if (!scene) {
			std::fprintf(stderr, "frame %d: %s\n", f, scene.error().message.c_str());
			return;
		}
		if (!*scene) {
			return;
		}
		auto drawn = renderer->render(**scene);
		PT_CHECK(drawn.has_value());
		if (!drawn) {
			return;
		}
		(*drawing)->pictureEnded();
		const auto lit = std::ranges::count_if(drawn->rgba, [](std::uint8_t v) { return v != 0 && v != render::kOpaque; });
		PT_CHECK(lit > 0);
		if (folder == nullptr) {
			return;
		}
		char name[16];
		std::snprintf(name, sizeof name, "/%05d.ppm", f);
		if (std::FILE *out = std::fopen((std::string(folder) + name).c_str(), "wb")) {
			std::fprintf(out, "P6 %u %u 255\n", drawn->extent.width, drawn->extent.height);
			for (std::size_t i = 0; i < drawn->rgba.size(); i += render::kRgbaBytes) {
				std::fwrite(&drawn->rgba[i], 1, render::kColorChannels, out);
			}
			std::fclose(out);
		}
	});
	(*drawing)->end();
}

}  // namespace

int main() {
	turns();
	loaded();
	playersRom();
	return test::finish("legend_view_test");
}
