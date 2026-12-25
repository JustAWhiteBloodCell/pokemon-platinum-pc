// The round shadow under people (docs/design/overworld-view.md, Shadows).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "apps/play.h"
#include "apps/play_drawing.h"
#include "apps/play_shadow.h"
#include "play.h"
#include "render/renderer.h"
#include "rom_fixture.h"

namespace pt::play_test {

void shadowLooks() {
	PT_CHECK(!apps::isShadowless(0x00, false) && !apps::isShadowless(0x20, false) && !apps::isShadowless(0x21, false));
	constexpr auto kNone = std::to_array<std::uint8_t>(
			{0x02, 0x03, 0x10, 0x15, 0x16, 0x17, 0x1D, 0x2C, 0xA1, 0xA4, 0xA7, 0xA8});
	for (const std::uint8_t kind : kNone) {
		PT_CHECK(apps::isShadowless(kind, false) && apps::isShadowless(kind, true));
	}
	PT_CHECK(!apps::isShadowless(0xA0, false) && !apps::isShadowless(0xA9, false));
	for (const std::uint8_t kind : std::to_array<std::uint8_t>({0x73, 0x75, 0x78, 0x7C})) {
		PT_CHECK(apps::isShadowless(kind, false) && !apps::isShadowless(kind, true));
	}
	PT_CHECK(apps::isShadowlessZone(89) && !apps::isShadowlessZone(88) && apps::isShadowlessZone(573) &&
			 apps::isShadowlessZone(583) && !apps::isShadowlessZone(584));
	PT_CHECK(apps::shadowAt(3).alpha == 4 && apps::shadowAt(4).alpha == 14 && apps::shadowAt(9).alpha == 14);
	PT_CHECK((apps::shadowAt(10) == apps::ShadowLook{18, 1.25f, 1.25f} && apps::shadowAt(16) == apps::shadowAt(10)));
	PT_CHECK((apps::shadowAt(17) == apps::ShadowLook{18, 1.25f, 1} && apps::shadowAt(19) == apps::shadowAt(17)));
	// From noon's to the evening's at 17: the depth alone, by 1/256 an update; from 19 to 20, the alpha by 1/8.
	const apps::ShadowLook noon = apps::shadowAt(12), late = apps::shadowAt(18), night = apps::shadowAt(21);
	PT_CHECK(apps::easedShadow(noon, late, 0) == noon && apps::easedShadow(noon, late, 63).depth > 1 &&
			 apps::easedShadow(noon, late, 64) == late && apps::easedShadow(noon, late, 1000) == late);
	PT_CHECK(apps::easedShadow(late, night, 8).alpha == 17 && apps::easedShadow(late, night, 80) == night &&
			 apps::easedShadow(night, late, 79).alpha < 18);
	PT_CHECK(apps::shadowAt(20).alpha == 8 && apps::shadowAt(23).alpha == 8 && apps::shadowAt(0).alpha == 4);
}

// Play's picture on Route 201 at noon, the player beside the grass.
void shadowInPlay(const rom::Image &image, const apps::PlayOptions &base) {
	apps::PlayOptions options = base;
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 852};
	options.facing = sim::Facing::Right;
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
	std::uint64_t later = 0;  // frames on: the shadow eases to another hour's
	const auto drawn = [&](std::uint8_t hour) {
		(*drawing)->setTime(hour, 0, 0);
		sim::FieldState state = (*game)->state();
		state.frames += later;
		auto scene = (*drawing)->at(state, 4.0f / 3);
		PT_CHECK(scene.has_value());
		auto picture = scene ? renderer->render(*scene) : std::unexpected(render::Error{"no scene"});
		PT_CHECK(picture.has_value());
		return picture ? std::move(*picture) : render::Picture{};
	};
	// The darkest of two rows of ground just south of the player's feet, against the brightest: 1 without a shadow.
	const auto darkest = [&](std::uint8_t hour) {
		constexpr int kWide = 256, kWest = 113, kEast = 129, kNorth = 100, kSouth = 101;
		const render::Picture picture = drawn(hour);
		int least = 255, most = 1;
		for (int y = kNorth; y <= kSouth && !picture.rgba.empty(); ++y) {
			for (int x = kWest; x <= kEast; ++x) {
				const int green = picture.rgba[static_cast<std::size_t>((y * kWide + x) * 4 + 1)];
				least = std::min(least, green), most = std::max(most, green);
			}
		}
		return static_cast<float>(least) / static_cast<float>(most);
	};
	const float noon = darkest(12), changing = darkest(21);
	later = 2 * 80;
	const float evening = darkest(21);
	// The ground is lit in the hour's color, so the shares round apart by a little.
	PT_CHECK(std::fabs(changing - noon) < 0.03f);
	later = 0;
	PT_CHECK(noon > 0.5f && noon < 0.65f && evening > 0.75f && evening < 0.88f);
	// The step into the grass: it goes as the step begins.
	for (int frame = 0; frame < apps::kStepShows + 2; ++frame) {
		PT_CHECK((darkest(12) < 0.65f) == ((*game)->state().frame < apps::kStepShows));
		PT_CHECK((*game)->step({.dx = 1}).has_value());
	}
}

// Twinleaf Town (zone 411): a house's lintel hides the red of the player's cap, which is seen in the open (play.md, Where).
void lintelHides(const rom::Image &image, const apps::PlayOptions &base) {
	const auto redOfCap = [&](std::array<std::int32_t, 2> at) {
		apps::PlayOptions options = base;
		options.zone = 411;
		options.at = at;
		options.facing = sim::Facing::Right;
		auto game = apps::Game::create(image, options);
		const fs::Tree tree(image);
		auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
		auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
							   : std::unexpected(device.error());
		PT_CHECK(game.has_value() && renderer.has_value());
		if (!game || !renderer) {
			return -1;
		}
		auto drawing = apps::PlayDrawing::create(*renderer, image, tree, nullptr, options);
		auto scene = drawing ? (*drawing)->at((*game)->state(), 4.0f / 3) : std::unexpected(drawing.error());
		auto picture = scene ? renderer->render(*scene) : std::unexpected(render::Error{"no scene"});
		PT_CHECK(picture.has_value());
		if (!picture) {
			return -1;
		}
		constexpr std::size_t kWide = 256, kWest = 108, kEast = 150, kNorth = 60, kSouth = 112;
		int out = 0;
		for (std::size_t y = kNorth; y < kSouth; ++y) {
			for (std::size_t x = kWest; x < kEast; ++x) {
				const std::uint8_t *c = &picture->rgba[(y * kWide + x) * 4];
				out += c[0] >= 192 && c[1] < 128 && c[2] < 144 ? 1 : 0;
			}
		}
		return out;
	};
	PT_CHECK(redOfCap({116, 885}) == 0);
	PT_CHECK(redOfCap({112, 880}) > 50);
}

}  // namespace pt::play_test
