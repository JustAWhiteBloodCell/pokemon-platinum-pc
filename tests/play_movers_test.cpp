// The models that move by themselves, drawn (docs/re/moving-models.md).
#include <cstdint>
#include <optional>
#include <vector>

#include "apps/play.h"
#include "apps/play_drawing.h"
#include "render/renderer.h"
#include "rom_fixture.h"

using namespace pt;

#include "play.h"

namespace pt::play_test {

// Jubilife City (zone 3): what moves is in view and changes with the field's frame, a pose every 2, and starts over
// when the field does.
void modelsMove(const rom::Image &image, const apps::PlayOptions &base) {
	apps::PlayOptions options = base;
	options.zone = 3;
	options.at = std::array<std::int32_t, 2>{156, 749};  // beside a building with a screen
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
	sim::FieldState state = (*game)->state();
	const auto shown = [&](std::uint64_t frames) {
		state.frames = frames;
		auto scene = (*drawing)->at(state, 4.0f / 3);
		auto picture = scene ? renderer->render(*scene) : std::unexpected(render::Error{"no scene"});
		PT_CHECK(picture.has_value());
		return picture ? picture->rgba : std::vector<std::uint8_t>{};
	};
	constexpr std::uint64_t kStart = 1000, kLater = 1031;
	const auto first = shown(kStart), same = shown(kStart + 1), later = shown(kLater);
	const auto [placed, inView] = (*drawing)->movers();
	PT_CHECK(placed > 0 && inView > 0 && inView < placed);
	PT_CHECK(!first.empty() && same == first);
	PT_CHECK(later != first);
	(*drawing)->fieldLeft();
	PT_CHECK(shown(kLater) == first && shown(kLater + kLater - kStart) == later);
}

}  // namespace pt::play_test
