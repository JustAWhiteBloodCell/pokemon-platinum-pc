// 573's trips by ship and boat in play (docs/re/script-commands/500-599.md, Command 573). With PT_SAIL_PICTURES the
// pictures are written there, for a look beside the game's.
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

#include "apps/play.h"
#include "apps/play_drawing.h"
#include "apps/play_sail.h"
#include "play.h"
#include "render/renderer.h"
#include "rom_fixture.h"
#include "script/sail.h"

namespace pt::play_test {
namespace {

// The boat of 573 from zone 165 to 188 (script-commands/500-599.md, Command 573): the prop is found, the camera goes with
// it while the player stays, and the player is in the new zone with the camera back on them.
void boatRidden(const rom::Image &image, apps::PlayOptions options) {
	constexpr std::uint16_t kFrom = 165, kTo = 188;
	constexpr int kWarp = 574, kGoesOn = 647;
	options.zone = kFrom;
	options.at = std::array<std::int32_t, 2>{356, 246};
	options.scripts.sail = script::Sail{2, 3, kTo, 623, 434};
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	const sim::FieldState &s = (*game)->state();
	int warped = 0, over = 0;
	for (int frame = 1; frame <= 2 * kGoesOn && over == 0; ++frame) {
		PT_CHECK((*game)->step({}).has_value());
		const auto &sail = (*game)->scripts().sail;
		warped = warped == 0 && s.zone == kTo ? frame : warped;
		over = sail ? 0 : frame;
		if (sail && s.zone == kFrom) {
			PT_CHECK(s.cameraShift == script::sailCamera(*sail) && s.x == 356 && s.z == 246);
		} else {
			PT_CHECK((s.cameraShift == std::array<std::int32_t, 3>{} && s.x == 623 && s.z == 434 && s.facing == sim::Facing::Right));
		}
	}
	PT_CHECK(warped == kWarp && over == kGoesOn && (*game)->scriptError().empty());
	if (warped != kWarp || over != kGoesOn) {
		std::fprintf(stderr, "boatRidden: in zone %d at %d, over at %d\n", s.zone, warped, over);
	}
}

void write(const render::Picture &drawn, const std::string &name) {
	const char *folder = std::getenv("PT_SAIL_PICTURES");
	std::FILE *f = folder == nullptr ? nullptr : std::fopen((std::string(folder) + "/" + name + ".ppm").c_str(), "wb");
	if (f == nullptr) {
		return;
	}
	std::fprintf(f, "P6 %u %u 255\n", drawn.extent.width, drawn.extent.height);
	for (std::size_t i = 0; i < drawn.rgba.size(); i += 4) {
		std::fwrite(&drawn.rgba[i], 1, 3, f);
	}
	std::fclose(f);
}

// The ship leaves Canalave City: its model goes with the camera, so it stays in the middle of the picture, while the one
// at the pier behind it stays where it is.
void shipLeaves(render::Renderer &renderer, const rom::Image &image, const fs::Tree &tree, apps::PlayOptions options) {
	options.zone = 33;
	options.at = std::array<std::int32_t, 2>{44, 750};
	options.scripts.sail = script::Sail{3, 3, 288, 100, 502};
	auto game = apps::Game::create(image, options);
	auto drawing = apps::PlayDrawing::create(renderer, image, tree, nullptr, options);
	PT_CHECK(game.has_value() && drawing.has_value());
	if (!game || !drawing) {
		return;
	}
	for (int frame = 1; frame <= 600; ++frame) {
		PT_CHECK((*game)->step({}).has_value());
		if (frame != 60 && frame != 300 && frame != 480 && frame != 540 && frame != 600) {
			continue;
		}
		const auto drawn = [&](std::optional<script::Sail> sail) {
			(*drawing)->showSail(sail);
			auto scene = (*drawing)->at((*game)->state(), 4.0f / 3);
			PT_CHECK(scene.has_value());
			auto picture = scene ? renderer.render(*scene) : std::unexpected(render::Error{"no scene"});
			PT_CHECK(picture.has_value());
			return picture ? *picture : render::Picture{};
		};
		const render::Picture still = drawn(std::nullopt), gone = drawn((*game)->scripts().sail);
		PT_CHECK(!gone.rgba.empty() && gone.rgba != still.rgba);
		write(gone, "leaves-" + std::to_string(frame));
	}
}

// The scene at sea of each trip: something is drawn, black at the end of its fade, and it moves.
void atSea(render::Renderer &renderer, const rom::Image &image, const fs::Tree &tree) {
	const auto lights = assets::readFieldLights(image, tree);
	PT_CHECK(lights.has_value());
	if (!lights) {
		return;
	}
	constexpr std::uint32_t kNoon = 12 * 60 * 60 / 2;
	const assets::SeenLight light = lights->of(33, kNoon, apps::SailDrawing::sight());
	const auto drawing = apps::SailDrawing::create(renderer, tree, nullptr);
	for (std::uint8_t kind = 0; kind < script::kSailKinds; ++kind) {
		std::vector<std::uint8_t> before;
		for (const std::uint16_t at : std::array<std::uint16_t, 5>{30, 60, 100, 150, 201}) {
			const std::uint8_t dark = at == 201 ? 16 : 0;
			const auto scene = drawing->scene(kind, at, light, dark);
			PT_CHECK(scene.has_value());
			if (!scene) {
				std::fprintf(stderr, "%s\n", scene.error().message.c_str());
				return;
			}
			auto drawn = renderer.render(*scene);
			PT_CHECK(drawn.has_value());
			if (!drawn) {
				return;
			}
			std::size_t black = 0;
			for (std::size_t i = 0; i < drawn->rgba.size(); i += 4) {
				black += drawn->rgba[i] + drawn->rgba[i + 1] + drawn->rgba[i + 2] == 0;
			}
			PT_CHECK(dark != 0 ? black == drawn->rgba.size() / 4 : black < drawn->rgba.size() / 100);
			PT_CHECK(drawn->rgba != before);
			before = drawn->rgba;
			if (dark == 0) {
				const auto night = drawing->scene(kind, at, lights->of(33, 0, apps::SailDrawing::sight()), dark);
				auto other = night ? renderer.render(*night) : std::unexpected(render::Error{"no scene"});
				PT_CHECK(other && other->rgba != drawn->rgba);  // the hour's light is on it
			}
			write(*drawn, "sea-" + std::to_string(kind) + "-" + std::to_string(at));
		}
	}
}

}  // namespace

void sailed(const rom::Image &image, apps::PlayOptions options) {
	boatRidden(image, options);
	const fs::Tree tree(image);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(device.error());
	PT_CHECK(renderer.has_value());
	if (renderer) {
		shipLeaves(*renderer, image, tree, options);
		atSea(*renderer, image, tree);
	}
}

}  // namespace pt::play_test
