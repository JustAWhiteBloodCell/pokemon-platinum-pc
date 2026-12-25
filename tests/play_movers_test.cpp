// The models that move by themselves, drawn (docs/re/moving-models.md).
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "apps/play.h"
#include "apps/play_drawing.h"
#include "render/renderer.h"
#include "rom_fixture.h"

using namespace pt;

#include "play.h"

namespace pt::play_test {

namespace {

// A place of the ROM, drawn at any frame.
struct Stage {
	sim::FieldState state;
	std::unique_ptr<render::Device> device;
	std::unique_ptr<render::Renderer> renderer;
	std::unique_ptr<apps::PlayDrawing> drawing;

	std::vector<std::uint8_t> shown(std::uint64_t frames) {
		state.frames = frames;
		auto scene = drawing->at(state, 4.0f / 3);
		auto picture = scene ? renderer->render(*scene) : std::unexpected(render::Error{"no scene"});
		PT_CHECK(picture.has_value());
		return picture ? picture->rgba : std::vector<std::uint8_t>{};
	}
};

std::optional<Stage> stageAt(const rom::Image &image, const fs::Tree &tree, const apps::PlayOptions &base, std::uint16_t zone,
							 std::array<std::int32_t, 2> at) {
	apps::PlayOptions options = base;
	options.zone = zone;
	options.at = at;
	auto game = apps::Game::create(image, options);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(device.error());
	PT_CHECK(game.has_value() && renderer.has_value());
	if (!game || !renderer) {
		return std::nullopt;
	}
	Stage out{(*game)->state(), std::move(*device), std::make_unique<render::Renderer>(std::move(*renderer)), nullptr};
	auto drawing = apps::PlayDrawing::create(*out.renderer, image, tree, nullptr, options);
	PT_CHECK(drawing.has_value());
	if (!drawing) {
		return std::nullopt;
	}
	out.drawing = std::move(*drawing);
	return out;
}

constexpr std::uint64_t kStart = 1000;

// Jubilife City (zone 3): what moves is in view and changes with the field's frame, a pose every 2, and starts over
// when the field does.
void lampsAndScreens(const rom::Image &image, const fs::Tree &tree, const apps::PlayOptions &base) {
	auto stage = stageAt(image, tree, base, 3, {156, 749});  // beside a building with a screen
	if (!stage) {
		return;
	}
	constexpr std::uint64_t kLater = 1031;
	const auto first = stage->shown(kStart), same = stage->shown(kStart + 1), later = stage->shown(kLater);
	const auto [placed, inView] = stage->drawing->movers();
	PT_CHECK(placed > 0 && inView > 0 && inView < placed);
	PT_CHECK(!first.empty() && same == first);
	PT_CHECK(later != first);
	stage->drawing->fieldLeft();
	PT_CHECK(stage->shown(kLater) == first && stage->shown(kLater + kLater - kStart) == later);
}

// Route 207's honey tree (zone 353) shakes with a Pokémon on it, each kind its own way; and one that comes while the
// field is there, only from the field's next start.
void honeyTreeShakes(const rom::Image &image, const fs::Tree &tree, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 353;
	auto stage = stageAt(image, tree, base, kZone, {311, 712});
	if (!stage) {
		return;
	}
	constexpr std::uint64_t kMidShake = 6;
	std::uint64_t now = kStart;
	const auto shaken = [&](const apps::TreeShakes &trees) {
		stage->drawing->showTrees(trees);
		stage->drawing->fieldLeft();
		now += 100;
		static_cast<void>(stage->shown(now));
		return stage->shown(now + kMidShake);
	};
	const auto still = shaken({}), first = shaken({{kZone, 1}}), second = shaken({{kZone, 2}}), third = shaken({{kZone, 3}});
	PT_CHECK(first != still && second != still && third != still && first != second && second != third && first != third);
	PT_CHECK(shaken({{kZone + 1, 1}}) == still && shaken({}) == still);
	stage->drawing->showTrees({{kZone, 1}});
	PT_CHECK(stage->shown(now + kMidShake) == still);
	stage->drawing->fieldLeft();
	static_cast<void>(stage->shown(now + 100));
	PT_CHECK(stage->shown(now + 100 + kMidShake) == first);
}

// Route 209's slope (zone 356) plays once as the player steps on it, 20 poses of 2 frames, and is as it was after.
void slopePlays(const rom::Image &image, const fs::Tree &tree, const apps::PlayOptions &base) {
	constexpr std::uint16_t kZone = 356;
	constexpr std::int32_t kColumn = 553, kBottom = 680;
	auto stepped = stageAt(image, tree, base, kZone, {kColumn, kBottom + 1});
	auto placed = stageAt(image, tree, base, kZone, {kColumn, kBottom});
	if (!stepped || !placed) {
		return;
	}
	static_cast<void>(stepped->shown(kStart));
	static_cast<void>(placed->shown(kStart));
	// The picture of standing on the slope's foot; the one put there has not stepped on it.
	stepped->state = placed->state;
	constexpr std::uint64_t kOn = kStart + 10, kLast = kOn + 39;
	static_cast<void>(stepped->shown(kOn));
	constexpr std::uint64_t kQuarter = kOn + 10;  // at half of its way the texture looks as at rest
	PT_CHECK(stepped->shown(kQuarter) != placed->shown(kQuarter));
	PT_CHECK(stepped->shown(kLast) != placed->shown(kLast));
	PT_CHECK(stepped->shown(kLast + 1) == placed->shown(kLast + 1));
}

}  // namespace

void modelsMove(const rom::Image &image, const apps::PlayOptions &base) {
	const fs::Tree tree(image);
	lampsAndScreens(image, tree, base);
	honeyTreeShakes(image, tree, base);
	slopePlays(image, tree, base);
}

}  // namespace pt::play_test
