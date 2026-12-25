// The field's weather as a picture (apps/weather_view.h): the fog's density table by level, how a weather comes and goes,
// its sprites' bounds and, with PT_ROM, every kind over Route 201; with PT_WEATHER_PICTURES the pictures written there
// (tools/harness/weather_kinds.py's are the game's).
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <string>

#include "apps/play.h"
#include "apps/play_parts.h"
#include "apps/weather_view.h"
#include "rom_fixture.h"

namespace {

using namespace pt;

void fog() {
	const apps::WeatherFog look{.slope = 3, .offset = 0x6B6F, .color = 0x6318};
	const render::Fog full = apps::fogOf(look, 0), half = apps::fogOf(look, 64), none = apps::fogOf(look, apps::kNoFog);
	PT_CHECK(full.slope == 3 && full.offset == 0x6B6F && full.color[0] == full.color[2]);
	PT_CHECK(full.density[0] == 0 && full.density[1] == 4 && full.density[31] == 124);
	PT_CHECK(half.density[16] == 0 && half.density[17] == 4 && half.density[31] == 60);
	PT_CHECK(none.density[31] == 0);
}

// Rain comes in over frames, gives way to nothing, and is there at once after a warp.
void change() {
	constexpr std::uint16_t kRain = 2;
	apps::WeatherShow show;
	apps::begin(show, 0);
	apps::step(show, kRain, {});
	PT_CHECK(show.shown == kRain && show.sprites.size() <= 1 && show.level > 100);
	constexpr int kIn = 200, kOut = 600;
	for (int i = 0; i < kIn; ++i) {
		apps::step(show, kRain, {});
	}
	PT_CHECK(show.level == 0 && show.sprites.size() > 4);
	int out = 0;
	for (; out < kOut && show.shown == kRain; ++out) {
		apps::step(show, 0, {});
	}
	PT_CHECK(show.shown == 0 && show.sprites.empty() && out > 100);
	apps::begin(show, kRain);
	PT_CHECK(show.level == 0 && !show.sprites.empty());
}

void bounds() {
	for (std::uint16_t kind = 0; kind <= apps::kWeathers; ++kind) {
		apps::WeatherShow show;
		apps::begin(show, kind);
		PT_CHECK(show.shown == (kind < apps::kWeathers ? kind : 0));
		constexpr int kFrames = 1000;
		for (int i = 0; i < kFrames; ++i) {
			apps::step(show, kind, {1, -1});
			PT_CHECK(show.sprites.size() <= apps::kMostWeatherSprites);
			PT_CHECK(std::ranges::all_of(show.sprites, [](const apps::WeatherSprite &s) {
				return s.x >= -64 && s.x < 320 && s.y <= 256;
			}));
		}
		PT_CHECK(apps::weatherLook(show.shown).fall.has_value() == !show.sprites.empty() || show.sprites.empty());
	}
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("weather_view_test: PT_ROM not set, the player's ROM not read\n");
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
	// Where weather_kinds.py stands.
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = {115, 854};
	auto game = apps::Game::create(*image, options);
	auto drawing = renderer ? apps::PlayDrawing::create(*renderer, *image, tree, nullptr, options)
							: std::unexpected(rom::Error{"no renderer"});
	PT_CHECK(game.has_value() && drawing.has_value());
	if (!game || !drawing) {
		return;
	}
	const sim::FieldState &state = (*game)->state();
	const char *folder = std::getenv("PT_WEATHER_PICTURES");
	constexpr float kAspect = 4.0f / 3;
	for (std::uint16_t kind = 0; kind < apps::kWeathers; ++kind) {
		auto fresh = apps::WeatherView::create(tree);
		PT_CHECK(fresh.has_value());
		if (!fresh) {
			return;
		}
		auto sky = (*fresh)->overlay(*renderer, kind, 0, (*drawing)->cameraOf(state.zone),
									 apps::parts::units(sim::cameraPosition(state)));
		PT_CHECK(sky.has_value());
		if (!sky) {
			std::fprintf(stderr, "weather %d: %s\n", kind, sky.error().message.c_str());
			continue;
		}
		const apps::WeatherLook &look = apps::weatherLook(kind);
		const bool behind = look.layer && look.layer->behind;
		PT_CHECK(sky->has_value() == ((look.layer && !behind) || look.fall));
		PT_CHECK((*fresh)->fog().has_value() == look.fog.has_value() && ((*fresh)->behind() != nullptr) == behind);
		(*drawing)->setWeather((*fresh)->fog(), (*fresh)->behind());
		if (folder == nullptr) {
			continue;
		}
		std::vector<apps::PlayDrawing::Overlay> under;
		if (*sky) {
			under.push_back(**sky);
		}
		auto scene = (*drawing)->at(state, kAspect, {}, {}, under);
		auto drawn = scene ? renderer->render(*scene) : std::unexpected(render::Error{scene.error().message});
		PT_CHECK(drawn.has_value());
		if (!drawn) {
			std::fprintf(stderr, "%s\n", drawn.error().message.c_str());
			return;
		}
		(*drawing)->pictureEnded();
		if (std::FILE *out = std::fopen(std::format("{}/{:02}.ppm", folder, kind).c_str(), "wb")) {
			std::fprintf(out, "P6 %u %u 255\n", drawn->extent.width, drawn->extent.height);
			for (std::size_t i = 0; i < drawn->rgba.size(); i += render::kRgbaBytes) {
				std::fwrite(&drawn->rgba[i], 1, render::kColorChannels, out);
			}
			std::fclose(out);
		}
	}
}

}  // namespace

int main() {
	fog();
	change();
	bounds();
	playersRom();
	return test::finish("weather_view_test");
}
