// 670's break and the surfing player (docs/design/field-moves.md, Break and Surf): which posed frame shows when, how
// high the surfer is drawn, and, with the player's ROM, the posed models of both breaks and the surfer's ride.

#include <cstdio>
#include <cstdlib>

#include "apps/play.h"
#include "assets/zone.h"
#include "rom_fixture.h"

using namespace pt;

namespace {

void timing() {
	PT_CHECK(!apps::breakFrame(0, 45) && !apps::breakFrame(apps::kBreakFirstStep - 1, 45));
	// tools/harness/break_check.py: the pictures change on odd frames from 5, frame 1 first, frame 43 last at 89.
	PT_CHECK(apps::breakFrame(5, 44) == 1u && apps::breakFrame(6, 44) == 1u && apps::breakFrame(7, 44) == 2u);
	PT_CHECK(apps::breakFrame(89, 44) == 43u && apps::breakFrame(90, 44) == 43u && !apps::breakFrame(91, 44));
}

void surfing() {
	// tools/harness/surf_draw.py: 8 units, a quarter more every second frame to 11, back down, 48 frames a cycle.
	PT_CHECK(apps::surfRise(0) == 8 && apps::surfRise(1) == 8 && apps::surfRise(2) == 8.25f && apps::surfRise(24) == 11);
	PT_CHECK(apps::surfRise(26) == 10.75f && apps::surfRise(46) == 8.25f && apps::surfRise(48) == 8 && apps::surfRise(72) == 11);
	// Two frames at each height from the hop's first, then 0.
	PT_CHECK(apps::hopHeight(1) == 8 && apps::hopHeight(2) == 8 && apps::hopHeight(3) == 11 && apps::hopHeight(5) == 12);
	PT_CHECK(apps::hopHeight(11) == 6 && apps::hopHeight(12) == 6 && apps::hopHeight(13) == 0 && apps::hopHeight(16) == 0);
	// The trainer's "!" (trainer-sight.md, The mark): two frames at each height from sim::kEmoteFrom, then 0.
	PT_CHECK(apps::markHop(0) == 0 && apps::markHop(sim::kEmoteFrom) == 6 && apps::markHop(sim::kEmoteFrom + 1) == 6);
	PT_CHECK(apps::markHop(sim::kEmoteFrom + 4) == 12 && apps::markHop(sim::kEmoteFrom + 12) == 0 &&
			 apps::markHop(sim::kEmoteTo) == 0);
	// A ledge's jump (field-movement.md, Ledges): 0 on its first two frames, up to 12 pixels, 0 on its last four.
	PT_CHECK(apps::jumpHeight(0) == 0 && apps::jumpHeight(1) == 0 && apps::jumpHeight(2) == 6 && apps::jumpHeight(10) == 12);
	PT_CHECK(apps::jumpHeight(27) == 4 && apps::jumpHeight(28) == 0 && apps::jumpHeight(31) == 0);
	// surf_draw.py, and with `girl`: the boy sits in 178, the girl (97 or 263) in 179; other looks have no seat.
	PT_CHECK(apps::surfLookOf(0) == 178 && apps::surfLookOf(97) == 179 && apps::surfLookOf(263) == 179);
	PT_CHECK(!apps::surfLookOf(1).has_value());
	// Reflections: the kind by behaviour, and the width's swing from 1 up to 1.125, down to 0.875 and back in 64
	// frames.
	PT_CHECK(apps::reflectionOn(0x10) == apps::Reflection::Water && apps::reflectionOn(0x16) == apps::Reflection::Ripple);
	PT_CHECK(apps::reflectionOn(0x1D) == apps::Reflection::Still && apps::reflectionOn(0x2C) == apps::Reflection::Still);
	PT_CHECK(!apps::reflectionOn(0).has_value() && !apps::reflectionOn(0x11).has_value());
	using apps::reflectionWidth;
	PT_CHECK(reflectionWidth(apps::Reflection::Water, 0) == 1 && reflectionWidth(apps::Reflection::Water, 1) == 1);
	PT_CHECK(reflectionWidth(apps::Reflection::Water, 2) == 1 + 1.0f / 64);
	PT_CHECK(reflectionWidth(apps::Reflection::Water, 16) == 1.125f && reflectionWidth(apps::Reflection::Ripple, 18) == 1.125f - 1.0f / 64);
	PT_CHECK(reflectionWidth(apps::Reflection::Water, 48) == 0.875f && reflectionWidth(apps::Reflection::Water, 64) == 1);
	PT_CHECK(reflectionWidth(apps::Reflection::Still, 16) == 1);
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("field_effect_test: PT_ROM not set, the player's ROM is not checked\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	const fs::Tree tree(*image);
	const convert::ViewAxes view;
	static constexpr std::uint32_t cut[] = {0, 1, 2}, rock[] = {4, 5, 6, 7};
	for (const auto &[model, animations] : {std::pair{3u, std::span<const std::uint32_t>(cut)}, std::pair{8u, std::span<const std::uint32_t>(rock)}}) {
		auto scene = assets::loadPosedModel(tree, nullptr, apps::kBreakArchive, model, animations, &view);
		PT_CHECK(scene.has_value());
		if (!scene) {
			std::fprintf(stderr, "%s\n", scene.error().message.c_str());
			continue;
		}
		std::size_t groups = 0;
		for (const assets::ZoneBatch &b : scene->batches)
			groups = std::max<std::size_t>(groups, b.group.value_or(0) + 1);
		PT_CHECK(groups > 40 && groups <= 45 && scene->notes.empty());
		for (const std::string &note : scene->notes)
			std::printf("model %u: %s\n", model, note.c_str());
	}
	auto ride = assets::loadPosedModel(tree, nullptr, apps::kSurfArchive, apps::kSurfRide);
	PT_CHECK(ride.has_value() && !ride->batches.empty() && ride->notes.empty());
}

}  // namespace

int main() {
	timing();
	surfing();
	playersRom();
	return test::finish("field_effect_test");
}
