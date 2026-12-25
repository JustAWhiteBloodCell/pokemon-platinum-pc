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
	apps::step(show, kRain);
	PT_CHECK(show.shown == kRain && show.sprites.size() <= 1 && show.level > 100);
	constexpr int kIn = 200, kOut = 600;
	for (int i = 0; i < kIn; ++i) {
		apps::step(show, kRain);
	}
	PT_CHECK(show.level == 0 && show.sprites.size() > 4);
	int out = 0;
	for (; out < kOut && show.shown == kRain; ++out) {
		apps::step(show, 0);
	}
	PT_CHECK(show.shown == 0 && show.sprites.empty() && out > 100);
	apps::begin(show, kRain);
	PT_CHECK(show.level == 0 && !show.sprites.empty());
}

// Fades over a zone's edge, in steps, as the harness measured them: the old one's fog goes a level a step whatever it
// came by, but light snow's in two; a layer fades over its own steps; and the new one starts kWeatherLoadSteps later.
void fades() {
	const auto stepsUntil = [](apps::WeatherShow &show, std::uint16_t word, auto done) {
		int steps = 0;
		for (constexpr int kMost = 1000; steps < kMost && !done(show); ++steps) {
			apps::step(show, word);
		}
		return steps;
	};
	const auto clear = [](const apps::WeatherShow &s) { return s.level >= apps::kNoFog; };
	for (const auto &[kind, steps] : {std::pair{2, 127}, {6, 127}, {8, 127}, {14, 127}, {5, 254}}) {
		apps::WeatherShow show;
		apps::begin(show, static_cast<std::uint16_t>(kind));
		const int out = stepsUntil(show, 0, clear);
		PT_CHECK(out >= steps - 1 && out <= steps + 1);
	}
	for (const auto &[kind, steps] : {std::pair{8, 30}, {13, 8}, {14, 30}}) {
		apps::WeatherShow show;
		apps::begin(show, 0);
		const int in = stepsUntil(show, static_cast<std::uint16_t>(kind), [](const auto &s) { return s.layer >= 1; });
		PT_CHECK(in >= apps::kWeatherLoadSteps + steps && in <= apps::kWeatherLoadSteps + steps + 1);
	}
}

// Lightning, in steps as the harness measured it: two up by the same 200 to 679 hundredths, then down by 36 or 200 to 0;
// after a slow one at least 100 steps and at most 459, after a fast one 15 at most. None begins once it goes.
void lightning() {
	constexpr std::uint16_t kLightning = 17;
	apps::WeatherShow show;
	apps::begin(show, kLightning);
	std::vector<std::int32_t> seen{0};
	constexpr int kSteps = 20000;
	for (int i = 0; i < kSteps; ++i) {
		apps::step(show, kLightning);
		seen.push_back(show.flash.strength);
	}
	int slow = 0, fast = 0;
	for (std::size_t i = 1; i + 4 < seen.size(); ++i) {
		if (seen[i - 1] != 0 || seen[i] == 0) {
			continue;
		}
		const std::int32_t rise = seen[i], fall = seen[i + 1] - seen[i + 2];
		PT_CHECK(rise >= 200 && rise < 680 && seen[i + 1] == 2 * rise && (fall == 36 || fall == 200));
		std::size_t end = i;
		while (end < seen.size() && seen[end] != 0) {
			++end;
		}
		std::size_t next = end;
		while (next < seen.size() && seen[next] == 0) {
			++next;
		}
		if (next < seen.size()) {
			(fall == 36 ? slow : fast) += 1;
			PT_CHECK(fall == 36 ? next - end >= 100 && next - end < 463 : next - end <= 17);
		}
	}
	PT_CHECK(slow > fast && fast > 5);
	for (int i = 0; i < 100 && show.shown != 0; ++i) {
		apps::step(show, 0);
	}
	PT_CHECK(show.shown == 0 && show.flash.strength == 0);
}

void bounds() {
	for (std::uint16_t kind = 0; kind <= apps::kWeathers; ++kind) {
		apps::WeatherShow show;
		apps::begin(show, kind);
		PT_CHECK(show.shown == (kind < apps::kWeathers ? kind : 0));
		constexpr int kFrames = 1000;
		for (int i = 0; i < kFrames; ++i) {
			apps::moveGround(show, {1, -1});
			apps::step(show, kind);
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
	// The lightning brightens the picture and darkens no pixel of it.
	if (auto storm = apps::WeatherView::create(tree)) {
		constexpr std::uint16_t kLightning = 17;
		constexpr std::uint64_t kMost = 1200;
		std::optional<apps::PlayDrawing::Overlay> light;
		for (std::uint64_t frame = 0; frame < kMost && !light; ++frame) {
			PT_CHECK((*storm)->overlay(*renderer, kLightning, frame, (*drawing)->cameraOf(state.cameraZone),
									   apps::parts::units(sim::cameraPosition(state))));
			light = (*storm)->light();
		}
		PT_CHECK(light && light->blend == render::Blend::Add);
		(*drawing)->setWeather({}, nullptr);
		const auto shown = [&](std::span<const apps::PlayDrawing::Overlay> under) {
			auto scene = (*drawing)->at(state, 4.0f / 3, {}, {}, under);
			return scene ? renderer->render(*scene) : std::unexpected(render::Error{scene.error().message});
		};
		const auto dark = shown({}), lit = light ? shown({&*light, 1}) : dark;
		PT_CHECK(dark && lit);
		if (dark && lit) {
			PT_CHECK(dark->rgba != lit->rgba);
			PT_CHECK(std::ranges::equal(dark->rgba, lit->rgba, std::ranges::less_equal{}));
		}
	}
	// It goes a step every second frame: the picture of the frame between is the same.
	if (auto sandstorm = apps::WeatherView::create(tree)) {
		constexpr std::uint16_t kSandstorm = 10;
		const auto show = [&](std::uint64_t frame) {
			const auto sky = (*sandstorm)->overlay(*renderer, kSandstorm, frame, (*drawing)->cameraOf(state.cameraZone),
												   apps::parts::units(sim::cameraPosition(state)));
			PT_CHECK(sky && *sky);
			return (*sandstorm)->show();
		};
		const apps::WeatherShow first = show(0), between = show(1), second = show(2);
		PT_CHECK(between.frame == first.frame && between.scrolled == first.scrolled);
		PT_CHECK(second.frame == first.frame + 1 && second.scrolled[0] == first.scrolled[0] + 12);
	}
	const char *folder = std::getenv("PT_WEATHER_PICTURES");
	constexpr float kAspect = 4.0f / 3;
	for (std::uint16_t kind = 0; kind < apps::kWeathers; ++kind) {
		auto fresh = apps::WeatherView::create(tree);
		PT_CHECK(fresh.has_value());
		if (!fresh) {
			return;
		}
		auto sky = (*fresh)->overlay(*renderer, kind, 0, (*drawing)->cameraOf(state.cameraZone),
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
		if (const auto light = (*fresh)->light()) {
			under.push_back(*light);
		}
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
	fades();
	lightning();
	bounds();
	playersRom();
	return test::finish("weather_view_test");
}
