// Shows a zone of the player's ROM: its map blocks and the buildings placed on them, with their textures, through
// the field camera (docs/design/overworld-view.md). The camera's values are guesses until the harness reads the game's.
//
// usage: pt_zone [--rom ROM] --zone N [--api vulkan|opengl] [--mode accurate|enhanced] [--no-buildings]
//                [--at X,Z] [--overview] [--picture OUT.ppm] [--software]
//   --rom       the player's ROM; PT_ROM by default
//   --zone      a zone of the zone table (docs/re/encounter-tables.md)
//   --at        the point looked at, in model units (a tile is 16); the middle of the zone by default
//   --overview  from straight above, the whole zone
//   --picture   draws one picture without a window, writes it as a PPM picture, and quits
// Keys: arrows walk the point looked at (a tile in 8 DS frames, as running), [ and ] turn the camera, = and - bring
// it nearer and farther, O the overview, N and P the next and previous zone, Escape quits.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>

#include "apps/pt_zone_draw.h"
#include "assets/zone.h"
#include "assets/zone_camera.h"
#include "platform/pacing.h"
#include "platform/window.h"
#include "user/directories.h"

using namespace pt;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_zone: %s\n", message.c_str());
	return 1;
}

bool writePpm(const std::string &path, const render::Picture &picture) {
	std::ofstream out(path, std::ios::binary);
	out << "P6\n" << picture.extent.width << " " << picture.extent.height << "\n255\n";
	for (std::size_t i = 0; i < picture.rgba.size(); i += 4) {
		out.write(reinterpret_cast<const char *>(&picture.rgba[i]), 3);
	}
	return static_cast<bool>(out);
}

std::array<float, 3> middle(const assets::ZoneScene &scene) {
	return {(scene.low[0] + scene.high[0]) / 2, 0, (scene.low[2] + scene.high[2]) / 2};
}

void describe(const assets::ZoneScene &scene, std::uint16_t zone) {
	std::printf("zone %u: %zu blocks, %zu buildings, %zu vertices, %zu triangles, %zu images, %zu batches\n", zone,
				scene.blocks, scene.buildings, scene.vertices.size(), scene.indices.size() / 3, scene.images.size(),
				scene.batches.size());
	for (const std::string &note : scene.notes) {
		std::printf("  %s\n", note.c_str());
	}
}

}  // namespace

int main(int argc, char **argv) {
	const char *fromEnvironment = std::getenv("PT_ROM");
	std::string romPath = fromEnvironment != nullptr ? fromEnvironment : "";
	std::optional<std::uint16_t> zone;
	std::optional<std::array<float, 3>> focus;
	render::Api api = render::Api::Automatic;
	render::Settings settings = render::Settings::accurate();
	assets::ZoneOptions options;
	std::string picture;
	bool software = false, top = false;
	for (int i = 1; i < argc; ++i) {
		const std::string_view arg = argv[i];
		if (arg == "--software") {
			software = true;
			continue;
		}
		if (arg == "--overview") {
			top = true;
			continue;
		}
		if (arg == "--no-buildings") {
			options.buildings = false;
			continue;
		}
		if (i + 1 >= argc) {
			return fail("an argument without its value: " + std::string(arg));
		}
		const std::string value = argv[++i];
		if (arg == "--rom") {
			romPath = value;
		} else if (arg == "--zone") {
			zone = static_cast<std::uint16_t>(std::strtoul(value.c_str(), nullptr, 10));
		} else if (arg == "--at") {
			char *end = nullptr;
			const float x = std::strtof(value.c_str(), &end);
			if (end == nullptr || *end != ',') {
				return fail("--at takes X,Z");
			}
			focus = {x, 0, std::strtof(end + 1, nullptr)};
		} else if (arg == "--api") {
			api = value == "opengl" ? render::Api::OpenGl : render::Api::Vulkan;
		} else if (arg == "--mode") {
			settings = value == "enhanced" ? render::Settings::enhanced() : render::Settings::accurate();
		} else if (arg == "--picture") {
			picture = value;
		} else {
			return fail("unknown argument: " + std::string(arg));
		}
	}
	if (romPath.empty() || !zone) {
		return fail("give the ROM (--rom or PT_ROM) and a zone (--zone N)");
	}
	auto image = rom::Image::load(romPath);
	if (!image) {
		return fail(image.error().message);
	}
	const fs::Tree tree(*image);
	std::optional<cache::Store> store;
	if (auto folder = user::cacheDirectory(user::processEnvironment())) {
		if (auto opened = cache::Store::open(*folder / "assets")) {
			store = std::move(*opened);
		}
	}
	cache::Store *cache = store ? &*store : nullptr;
	auto scene = assets::loadZone(*image, tree, cache, *zone, options);
	if (!scene) {
		return fail("zone " + std::to_string(*zone) + ": " + scene.error().message);
	}
	describe(*scene, *zone);
	assets::FieldCamera camera;
	std::array<float, 3> at = focus.value_or(middle(*scene));
	constexpr float aspect = 4.0f / 3;  // the DS's screen
	const auto view = [&](const assets::ZoneScene &s) {
		return top ? assets::overview(s.low, s.high, aspect) : assets::fieldView(camera, at, aspect);
	};

	if (!picture.empty()) {
		auto device = render::Device::create({api, software});
		if (!device) {
			return fail(device.error().message);
		}
		auto renderer = render::Renderer::create(**device, settings);
		if (!renderer) {
			return fail(renderer.error().message);
		}
		auto drawing = apps::ZoneDrawing::create(*renderer, *scene);
		if (!drawing) {
			return fail(drawing.error().message);
		}
		auto drawn = renderer->render(drawing->at(view(*scene)));
		if (!drawn) {
			return fail(drawn.error().message);
		}
		if (!writePpm(picture, *drawn)) {
			return fail("cannot write " + picture);
		}
		return 0;
	}

	auto window = platform::Window::create("pt_zone", {1024, 768}, api);
	if (!window) {
		return fail(window.error().message);
	}
	auto renderer = render::Renderer::create((*window)->device(), settings);
	if (!renderer) {
		return fail(renderer.error().message);
	}
	auto drawing = apps::ZoneDrawing::create(*renderer, *scene);
	if (!drawing) {
		return fail(drawing.error().message);
	}
	platform::Pacer pacer(platform::Window::now(), 1);
	bool left = false, right = false, up = false, down = false, turnLeft = false, turnRight = false, nearer = false,
		 farther = false;
	for (bool running = true; running;) {
		int step = 0;
		for (const platform::Event &event : (*window)->events()) {
			if (event.kind == platform::Event::Kind::Quit) {
				running = false;
				continue;
			}
			const bool held = event.kind == platform::Event::Kind::KeyDown;
			for (auto &[name, flag] : {std::pair<const char *, bool &>{"Left", left}, {"Right", right}, {"Up", up}, {"Down", down},
									   {"[", turnLeft}, {"]", turnRight}, {"=", nearer}, {"-", farther}}) {
				if (event.key == name) {
					flag = held;
				}
			}
			if (!held || event.repeat) {
				continue;
			}
			if (event.key == "Escape") {
				running = false;
			} else if (event.key == "O") {
				top = !top;
			} else if (event.key == "N") {
				step = 1;
			} else if (event.key == "P" && *zone > 0) {
				step = -1;
			}
		}
		if (step != 0) {
			const auto next = static_cast<std::uint16_t>(*zone + step);
			auto loaded = assets::loadZone(*image, tree, cache, next, options);
			if (!loaded) {
				std::fprintf(stderr, "pt_zone: zone %u: %s\n", next, loaded.error().message.c_str());
				zone = next;  // keep going past a zone that cannot be drawn
			} else if (auto waited = renderer->wait(); !waited) {
				return fail(waited.error().message);  // nothing drawn may still use the textures that go
			} else if (auto made = apps::ZoneDrawing::create(*renderer, *loaded)) {
				describe(*loaded, next);
				drawing = std::move(*made);
				scene = std::move(loaded);
				zone = next;
				at = middle(*scene);
			} else {
				std::fprintf(stderr, "pt_zone: %s\n", made.error().message.c_str());
			}
		}
		const auto due = static_cast<float>(pacer.due(platform::Window::now()));
		// Running is a tile (16 units) in 8 frames; the arrows move along the camera's own axes.
		const float forward = (up ? 2.0f : 0.0f) - (down ? 2.0f : 0.0f), sideways = (right ? 2.0f : 0.0f) - (left ? 2.0f : 0.0f);
		at[0] += due * (sideways * std::cos(camera.yaw) - forward * std::sin(camera.yaw));
		at[2] += due * (-sideways * std::sin(camera.yaw) - forward * std::cos(camera.yaw));
		camera.yaw += 0.03f * due * ((turnRight ? 1.0f : 0.0f) - (turnLeft ? 1.0f : 0.0f));
		camera.distance *= std::pow(1.02f, due * ((farther ? 1.0f : 0.0f) - (nearer ? 1.0f : 0.0f)));
		if (auto drawn = renderer->draw(drawing->at(view(*scene))); !drawn) {
			return fail(drawn.error().message);
		}
		if (auto presented = (*window)->present(*renderer); !presented) {
			return fail(presented.error().message);
		}
		(*window)->setTitle("pt_zone  zone " + std::to_string(*zone) + "  " + std::to_string(scene->blocks) + " blocks  " +
							std::to_string(scene->buildings) + " buildings  " + std::to_string(scene->indices.size() / 3) +
							" triangles  at " + std::to_string(static_cast<int>(at[0])) + "," +
							std::to_string(static_cast<int>(at[2])));
	}
	return 0;
}
