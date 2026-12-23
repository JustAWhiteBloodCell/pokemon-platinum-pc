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

// How long the Factory's 16 1 (at 0x721 of file 1) and 16 2 (at 0x812) keep their script, from the frame 16 runs to the
// frame the next command does, at each text speed, as tools/harness/frontier_text_pace.py saw the game print them: one
// letter every 8, 4 or 1 frames, as in the field.
void messagePace(const rom::Image &image) {
	struct Case {
		std::uint32_t at;
		std::uint8_t speed;
		std::uint32_t frames;
	};
	constexpr std::uint8_t kFactory = 3;
	constexpr std::uint16_t kFactoryFile = 1, kFactoryBank = 365;  // the scene table's row 3
	constexpr std::array<Case, 6> kCases{
		{{0x721, 0, 171}, {0x721, 1, 87}, {0x721, 2, 23}, {0x812, 0, 107}, {0x812, 1, 55}, {0x812, 2, 15}}};
	for (const Case &c : kCases) {
		apps::PlayOptions options;
		options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
		options.zone = 3;
		options.scripts.options = c.speed;
		frontier::State scene;
		scene.scene = kFactory;
		scene.file = kFactoryFile;
		scene.messages = kFactoryBank;
		scene.started = true;
		frontier::Context at;
		at.pc = c.at;
		scene.contexts.push_back(at);
		options.scripts.frontier = scene;
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game) {
			return;
		}
		apps::Game &g = **game;
		const auto pc = [&]() -> std::uint32_t {
			const auto &f = g.scripts().frontier;
			return f && !f->contexts.empty() ? f->contexts[0].pc : 0;
		};
		std::uint32_t frames = 0;
		PT_CHECK(g.step({}, true, true).has_value());
		const std::uint32_t waiting = pc();
		while (pc() == waiting && frames < 1000) {
			PT_CHECK(g.step({}, false, false).has_value());
			++frames;
		}
		std::printf("play_test: 16 at %#x, speed %d: %u frames (game %u)\n", c.at, c.speed, frames, c.frames);
		PT_CHECK(frames == c.frames);
	}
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

// A scene's 16 shows its bank's message as the field's, with its word slots as the buffers; the scene waits until the
// box says it is out and the game's frames after it, then 18 closes the box and takes the message away. The field's
// own message stays while the scene shows none.
void frontierSceneText() {
	constexpr std::uint16_t kBank = 365, kEntry = 3, kAtSpeed = 16, kCloseBox = 18;
	apps::FrontierData data;
	data.scenes = {{0, kBank}};
	data.files = {sceneFile({kAtSpeed, kEntry, kCloseBox, frontier::command::kEnd})};
	script::ScriptState field;
	const script::Message own{.bank = 9, .index = 9};
	field.message = own;
	auto first = frontier::begin(0, data.scenes[0], data.files[0]);
	PT_CHECK(first.has_value());
	if (!first) {
		return;
	}
	field.frontier = std::move(*first);
	field.frontier->started = true;
	field.frontier->words[1] = frontier::Word{frontier::WordKind::Number, 42, 0, 0};
	script::Input input;
	PT_CHECK(apps::stepFrontier(data, field, input).has_value());
	PT_CHECK(field.message == (script::Message{.bank = kBank, .index = kEntry}));
	const auto words = apps::sceneWords(field);
	PT_CHECK(words && words->kinds[1] == script::Text::Number && words->values[1] == 42 &&
			 words->kinds[0] == script::Text::None);
	PT_CHECK(apps::stepFrontier(data, field, input).has_value() && field.message && field.frontier &&
			 !field.frontier->contexts.empty());
	input.messageOut = true;
	constexpr int kAfterOut = 7;  // at mid (frontier-scripts.md, Text)
	for (int f = 0; f < kAfterOut; ++f) {
		PT_CHECK(apps::stepFrontier(data, field, input).has_value() && field.message);
	}
	PT_CHECK(apps::stepFrontier(data, field, input).has_value() && !field.message && !apps::sceneWords(field));
	field.message = own;
	PT_CHECK(apps::stepFrontier(data, field, input).has_value() && field.message == own);
}

// The Factory's 103 cases on the player's ROM, as tools/harness/frontier_factory_cases.py saw the game give them in
// mode 0 with the field generator at 0x12345678 as the new set starts: foe 1's species, foe 2's move 3, the foes' type,
// the look of the battle's trainer after 14, and the points.
void frontierFactoryRom(const rom::Image &image, const fs::Tree &tree) {
	auto data = apps::readFrontierData(image, tree);
	PT_CHECK(data.has_value());
	if (!data) {
		return;
	}
	script::Input input;
	input.towerSets = script::Input::FacilitySets{data->towerTrainers, data->towerSets};
	input.classLooks = data->classLooks;
	input.speciesTypes = data->speciesTypes;
	input.factoryPoints = data->factoryPoints;
	input.fieldSeed = 0x12345678u;
	// 92 0 0 0, 93 0, then each case (S, A, B) into 0x8000 + its index, and a wait.
	struct Case {
		std::uint8_t s, a, b;
		std::uint16_t want;
	};
	constexpr std::array<Case, 6> kCases{{{15, 1, 0, 184}, {16, 2, 3, 112}, {18, 0, 0, 11}, {14, 0, 0, 1},
										 {20, 0, 0, 12}, {35, 0, 0, 0}}};
	std::vector<std::uint8_t> file = sceneFile({92, 0, 0, 0, 93, 0});
	for (std::size_t i = 0; i < kCases.size(); ++i) {
		test::append16(file, 103);
		file.insert(file.end(), {kCases[i].s, kCases[i].a, kCases[i].b});
		test::append16(file, static_cast<std::uint32_t>(0x8000 + i));
	}
	for (const std::uint16_t h : {frontier::command::kRandom, std::uint16_t{0x8007}, std::uint16_t{2},
								  frontier::command::kEnd}) {
		test::append16(file, h);
	}
	data->files = {file};
	data->scenes = {{0, 0}};
	script::ScriptState field;
	field.frontier = frontier::State{};
	PT_CHECK(apps::stepFrontier(*data, field, input).has_value());
	PT_CHECK(field.frontier && !field.frontier->contexts.empty());
	if (field.frontier && !field.frontier->contexts.empty()) {
		for (std::size_t i = 0; i < kCases.size(); ++i) {
			PT_CHECK(field.frontier->contexts[0].locals[i] == kCases[i].want);
		}
	}
	messagePace(image);
}

}  // namespace pt::play_test
