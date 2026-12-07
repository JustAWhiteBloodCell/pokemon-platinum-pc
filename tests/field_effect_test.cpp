// 670's break (docs/design/field-moves.md, Break): which posed frame shows when, and, with the player's ROM, the
// posed models of both kinds.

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
}

}  // namespace

int main() {
	timing();
	playersRom();
	return test::finish("field_effect_test");
}
