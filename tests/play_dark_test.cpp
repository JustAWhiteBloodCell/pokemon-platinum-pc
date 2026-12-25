// The zones with fog, and the Hearthome Gym's beams (docs/re/map-blocks.md, Kind 2).
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "apps/play.h"
#include "apps/play_dark.h"
#include "apps/play_drawing.h"
#include "play.h"
#include "render/renderer.h"
#include "rom_fixture.h"

namespace pt::play_test {

void beamsAndFog() {
	using sim::Facing;
	PT_CHECK(apps::isDarkRoom(89) && apps::isDarkRoom(95) && !apps::isDarkRoom(88) && !apps::isDarkRoom(94));
	PT_CHECK(!apps::zoneFog(88, 0) && apps::zoneFog(89, 0)->density[0] == 109 && apps::zoneFog(90, 0)->density[31] == 119);
	PT_CHECK(apps::zoneFog(90, 1 << 4)->density[7] == 91 && apps::zoneFog(93, 0xEF)->density[7] == 109);
	const auto distortion = apps::zoneFog(573, 0);
	PT_CHECK(distortion && distortion == apps::zoneFog(583, 0) && !apps::zoneFog(584, 0));
	PT_CHECK(distortion && distortion->density[0] == 0 && distortion->density[31] == 62 && distortion->offset == 0x7600 &&
			 distortion->alpha == 16 && apps::zoneFog(89, 0)->alpha == render::kFogOpaque);
	const auto canalave = apps::zoneFog(35, 0);
	PT_CHECK(canalave && canalave->density == distortion->density && canalave->offset == 0x76A0 &&
			 canalave->alpha == render::kFogOpaque);
	// As tools/harness/map_block_gloom.py (beams) reads them: the player in the open, facing each way.
	PT_CHECK((apps::beamOf(Facing::Up, 2) == apps::Beam{{0, 1, -47}, 1, 0.5f}));
	PT_CHECK((apps::beamOf(Facing::Down, 2) == apps::Beam{{0, 16, 44}, 1, 0.5f}));
	PT_CHECK((apps::beamOf(Facing::Left, 2) == apps::Beam{{-45, 16, 10}, 1, 0.625f}));
	PT_CHECK((apps::beamOf(Facing::Right, 2) == apps::Beam{{45, 16, 10}, 1, 0.625f}));
	// And before a wall: 1.75 tiles count as 1.7.
	const auto near = [](float a, float b) { return std::fabs(a - b) < 0.01f; };
	const apps::Beam beam = apps::beamOf(Facing::Left, 1.75f);
	PT_CHECK(near(beam.place[0], -40.2f) && near(beam.place[2], 9.7f) && near(beam.length * 64, 35.2f));
	PT_CHECK((apps::beamOf(Facing::Left, -1) == apps::Beam{{-13, 16, 6}, 1, 0.125f}));
	PT_CHECK((apps::beamOf(Facing::Down, 9) == apps::beamOf(Facing::Down, apps::kLongestBeam)));
	// The tip, up in the model, comes to the person.
	const std::array<float, 3> tip{0, 1, 0};
	PT_CHECK((apps::turnBeam(Facing::Up, tip) == std::array<float, 3>{0, 0, 1}));
	PT_CHECK((apps::turnBeam(Facing::Down, tip) == std::array<float, 3>{0, 0, -1}));
	PT_CHECK((apps::turnBeam(Facing::Left, tip) == std::array<float, 3>{1, 0, 0}));
	PT_CHECK((apps::turnBeam(Facing::Right, tip) == std::array<float, 3>{-1, 0, 0}));
}

// Zone 95 with nobody near the player, who faces right: the floor is dark, but not where the beam falls.
void darkRoomInPlay(const rom::Image &image, const apps::PlayOptions &base) {
	apps::PlayOptions options = base;
	options.zone = 95;
	options.at = std::array<std::int32_t, 2>{10, 12};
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
	// The mean of a square's channels.
	const auto brightness = [&](std::uint8_t badges, int left, int top) {
		constexpr int kWide = 256, kSide = 6;
		(*drawing)->showBadges(badges);
		auto scene = (*drawing)->at((*game)->state(), 4.0f / 3);
		auto picture = scene ? renderer->render(*scene) : std::unexpected(render::Error{"no scene"});
		PT_CHECK(picture.has_value());
		int sum = 0;
		for (int y = top; picture && y < top + kSide; ++y) {
			for (int x = left; x < left + kSide; ++x) {
				for (int c = 0; c < 3; ++c) {
					sum += picture->rgba[static_cast<std::size_t>((y * kWide + x) * 4 + c)];
				}
			}
		}
		return sum / (kSide * kSide * 3);
	};
	constexpr int kBeamX = 156, kFloorX = 90, kY = 92;
	const int floor = brightness(0, kFloorX, kY), beam = brightness(0, kBeamX, kY);
	PT_CHECK(floor < 40 && beam > 2 * floor && brightness(1 << 4, kFloorX, kY) > floor);
}

}  // namespace pt::play_test
