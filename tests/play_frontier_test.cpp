// Play's runs of the Battle Frontier's scenes (apps/play_frontier.h).

#include "apps/play_frontier.h"
#include "frontier/commands.h"
#include "play.h"
#include "rom_fixture.h"

namespace pt::play_test {

namespace {

// A scene file with entry 0 at 8 (frontier-scripts.md, Files): `body` and nothing else.
std::vector<std::uint8_t> sceneFile(std::initializer_list<std::uint16_t> body) {
	constexpr std::uint32_t kFirstEntry = 4;
	std::vector<std::uint8_t> b;
	test::append32(b, kFirstEntry);
	test::append16(b, frontier::kListEnd);
	test::append16(b, 0);
	for (const std::uint16_t h : body) {
		test::append16(b, h);
	}
	return b;
}

}  // namespace

// Scene 0's 4 asks for scene 1 at entry 0 and ends; in the next frame play starts scene 1 there, and its end closes
// the scene, so the field's script goes on.
void frontierSceneChange() {
	apps::FrontierData data;
	data.scenes = {{0, 0}, {1, 0}};
	data.files = {sceneFile({frontier::command::kChangeScene, 1, 0}), sceneFile({frontier::command::kEnd})};
	script::ScriptState field;
	auto first = frontier::begin(0, data.scenes[0], data.files[0]);
	PT_CHECK(first.has_value());
	if (!first) {
		return;
	}
	field.frontier = std::move(*first);
	field.frontier->started = true;
	const script::Input input;
	PT_CHECK(apps::stepFrontier(data, field, input).has_value());
	PT_CHECK(field.frontier && field.frontier->contexts.empty() &&
			 field.frontier->request == (frontier::SceneRequest{1, 0}));
	PT_CHECK(apps::stepFrontier(data, field, input).has_value() && !field.frontier);
	field.frontier = frontier::State{};
	field.frontier->request = frontier::SceneRequest{2, 0};
	PT_CHECK(!apps::stepFrontier(data, field, input));
}

}  // namespace pt::play_test
