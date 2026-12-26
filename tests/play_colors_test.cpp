// Whose colors the models that play draws alone show under the field's light (docs/re/field-light.md, The row's colors).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <set>
#include <span>

#include "apps/play.h"
#include "apps/play_drawing.h"
#include "assets/field_light.h"
#include "assets/zone.h"
#include "play.h"
#include "render/renderer.h"
#include "rom_fixture.h"
#include "script/tram.h"

namespace pt::play_test {

namespace {

// The Great Marsh's tram has its materials' own colors under the field's light.
void tramColors(const rom::Image &image, apps::PlayOptions options) {
	using Color = std::array<std::uint8_t, 4>;
	constexpr std::uint8_t kNoon = 12;
	const fs::Tree tree(image);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(device.error());
	options.zone = script::kFirstTramZone;
	options.at = std::array<std::int32_t, 2>{65, 107};
	auto game = apps::Game::create(image, options);
	auto drawing = renderer ? apps::PlayDrawing::create(*renderer, image, tree, nullptr, options)
							: std::unexpected(rom::Error{"no renderer"});
	assets::ZoneOptions alone;
	alone.cells = false;
	alone.props = {script::kTramModel};
	const auto tram = assets::loadZone(image, tree, nullptr, options.zone, alone);
	PT_CHECK(game.has_value() && drawing.has_value() && tram && !tram->props.empty());
	if (!game || !drawing || !tram || tram->props.empty()) {
		return;
	}
	(*drawing)->setTime(kNoon, 0, 0);
	const auto shown = (*game)->gymModels();
	(*drawing)->showGymModels(shown);
	const auto scene = (*drawing)->at((*game)->state(), 4.0f / 3);
	PT_CHECK(scene.has_value() && shown.size() == 1);
	if (!scene || shown.size() != 1) {
		return;
	}
	// The light as the drawing has it: no material of the tram shines, so where it is looked at from does not count.
	const assets::SeenLight light = (*drawing)->lightIn(options.zone, {0, 0, -1});
	const std::set<Color> drawn = [&] {
		std::set<Color> out;
		for (const render::Vertex &v : scene->vertices) {
			out.insert(v.color);
		}
		return out;
	}();
	std::size_t missing = 0, others = 0, wrong = 0;
	std::set<Color> own;
	for (const assets::ZoneVertex &v : tram->props.front().scene.front().vertices) {
		if (assets::isLit(v)) {
			own.insert(assets::lit(v, light, false));
			missing += drawn.contains(assets::lit(v, light, false)) ? 0u : 1u;
		}
	}
	const std::array<float, 3> at{static_cast<float>(shown[0].at[0]) / 4096, static_cast<float>(shown[0].at[1]) / 4096,
								  static_cast<float>(shown[0].at[2]) / 4096};
	for (const assets::ZoneVertex &v : tram->props.front().scene.front().vertices) {
		const Color replaced = assets::lit(v, light, true);
		if (!assets::isLit(v) || own.contains(replaced)) {
			continue;
		}
		++others;  // a color only the light's own would give
		wrong += std::ranges::any_of(scene->vertices, [&](const render::Vertex &d) {
			return d.color == replaced && std::fabs(d.position[0] - v.position[0] - at[0]) < 0.01f &&
				   std::fabs(d.position[1] - v.position[1] - at[1]) < 0.01f && std::fabs(d.position[2] - v.position[2] - at[2]) < 0.01f;
		}) ? 1u : 0u;
	}
	PT_CHECK(missing == 0 && others > 0 && wrong == 0);
}

// A door of Canalave City as it opens: no color that the city with it shut has not. No door in a room is lit.
void doorColors(const rom::Image &image, apps::PlayOptions options) {
	const fs::Tree tree(image);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(device.error());
	options.zone = 33;
	options.at = std::array<std::int32_t, 2>{54, 743};
	auto game = apps::Game::create(image, options);
	auto drawing = renderer ? apps::PlayDrawing::create(*renderer, image, tree, nullptr, options)
							: std::unexpected(rom::Error{"no renderer"});
	PT_CHECK(game.has_value() && drawing.has_value());
	if (!game || !drawing) {
		return;
	}
	(*drawing)->setTime(12, 0, 0);
	std::array<std::set<std::array<std::uint8_t, 4>>, 2> colors;
	std::array<std::size_t, 2> vertices{};
	const script::Door opening{0, 53, 740, 70, script::kDoorOpens, 0};
	for (std::size_t k = 0; k < colors.size(); ++k) {
		(*drawing)->showDoors(std::span(&opening, k));
		const auto scene = (*drawing)->at((*game)->state(), 4.0f / 3);
		PT_CHECK(scene.has_value());
		if (!scene) {
			return;
		}
		vertices[k] = scene->vertices.size();
		for (const render::Vertex &v : scene->vertices) {
			colors[k].insert(v.color);
		}
	}
	PT_CHECK(vertices[1] > vertices[0] && std::ranges::includes(colors[0], colors[1]));
}

}  // namespace

void ownColors(const rom::Image &image, const apps::PlayOptions &options) {
	tramColors(image, options);
	doorColors(image, options);
}

}  // namespace pt::play_test
