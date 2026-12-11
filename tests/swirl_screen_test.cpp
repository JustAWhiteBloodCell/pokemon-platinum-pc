// Command 800's swirl (docs/design/field-menus.md, The swirl): its timeline against the values the harness logged; with
// PT_ROM, the model read from the player's ROM and drawn, and with PT_SWIRL_PICTURES the pictures written there for
// tools/harness/menu_swirl.py.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "apps/field_menu.h"
#include "apps/swirl_screen.h"
#include "rom_fixture.h"

namespace {

using namespace pt;

// Frames after 800 as tools/harness/menu_swirl.py counts them (the harness's frame less 1).
void timeline() {
	PT_CHECK(!apps::swirlAt(10).shown && apps::swirlAt(11).shown && apps::swirlAt(265).shown && !apps::swirlAt(266).shown);
	// The perspective angle each picture, as logged.
	const std::array<std::pair<std::uint32_t, std::uint16_t>, 8> angles{
		{{11, 4004}, {12, 3944}, {14, 3885}, {16, 3826}, {250, 148}, {252, 132}, {258, 84}, {260, 84}}};
	for (const auto &[elapsed, angle] : angles) {
		PT_CHECK(apps::swirlAt(elapsed).perspective == angle);
	}
	PT_CHECK(apps::swirlAt(11).frame == 1 && apps::swirlAt(12).frame == 2 && apps::swirlAt(14).frame == 3);
	// The half field of view's sine and cosine, as logged in the camera block.
	PT_CHECK((apps::swirlSinCos(4004) == std::array<std::int32_t, 2>{1533, 3798}));
	PT_CHECK((apps::swirlSinCos(3944) == std::array<std::int32_t, 2>{1509, 3808}));
	PT_CHECK((apps::swirlSinCos(148) == std::array<std::int32_t, 2>{57, 4096}));
	PT_CHECK((apps::swirlSinCos(84) == std::array<std::int32_t, 2>{31, 4096}));
	// The master brightness, as logged: 16 sixteenths toward black at the first picture, 0 from 42; the fade out from
	// 222, a step of 20 each 2 frames.
	const std::array<std::pair<std::uint32_t, std::uint8_t>, 12> levels{
		{{11, 16}, {12, 15}, {14, 14}, {40, 1}, {42, 0}, {217, 0}, {222, 1}, {228, 3}, {230, 4}, {240, 8}, {256, 15}, {258, 16}}};
	for (const auto &[elapsed, level] : levels) {
		PT_CHECK(apps::fadeLevel(apps::swirlAt(elapsed).fade) == level);
		if (apps::fadeLevel(apps::swirlAt(elapsed).fade) != level) {
			std::printf("swirl_screen_test: at %u the level is %u, not %u\n", elapsed, apps::fadeLevel(apps::swirlAt(elapsed).fade), level);
		}
	}
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("swirl_screen_test: PT_ROM not set, the player's ROM not read\n");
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
	PT_CHECK(renderer.has_value());
	if (!renderer) {
		return;
	}
	auto drawing = apps::SwirlDrawing::create(*renderer, tree, nullptr);
	PT_CHECK(drawing.has_value());
	if (!drawing) {
		std::fprintf(stderr, "%s\n", drawing.error().message.c_str());
		return;
	}
	const char *folder = std::getenv("PT_SWIRL_PICTURES");
	for (const std::uint32_t elapsed : {20u, 60u, 100u, 140u, 180u, 210u}) {
		const apps::SwirlShot shot = apps::swirlAt(elapsed);
		const render::Scene scene = (*drawing)->scene(shot);
		PT_CHECK(!scene.main.batches.empty());
		auto drawn = renderer->render(scene);
		PT_CHECK(drawn.has_value());
		if (!drawn) {
			continue;
		}
		// Something is drawn on the black.
		std::size_t lit = 0;
		for (std::size_t i = 0; i < drawn->rgba.size(); i += 4) {
			lit += drawn->rgba[i] + drawn->rgba[i + 1] + drawn->rgba[i + 2] > 0;
		}
		PT_CHECK(lit > 0);
		if (folder == nullptr) {
			continue;
		}
		// The fade as master brightness takes each colour toward black by level / 16.
		const unsigned level = apps::fadeLevel(shot.fade);
		if (std::FILE *f = std::fopen((std::string(folder) + "/engine_" + std::to_string(elapsed) + ".ppm").c_str(), "wb")) {
			std::fprintf(f, "P6 %u %u 255\n", drawn->extent.width, drawn->extent.height);
			for (std::size_t i = 0; i < drawn->rgba.size(); i += 4) {
				for (std::size_t k = 0; k < 3; ++k) {
					const auto c = static_cast<unsigned char>(drawn->rgba[i + k] - drawn->rgba[i + k] * level / 16);
					std::fwrite(&c, 1, 1, f);
				}
			}
			std::fclose(f);
		}
	}
}

}  // namespace

int main() {
	timeline();
	playersRom();
	return test::finish("swirl_screen_test");
}
