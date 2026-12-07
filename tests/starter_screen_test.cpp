// The starter screen (docs/design/starter-screen.md): its timeline in DS frames from 180, its keys, the pick and the
// cry; with PT_ROM, the models, text and art read from the player's ROM and a picture of the choice drawn.

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ranges>
#include <string>

#include "apps/starter_screen.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace {

using apps::StarterStage;

input::Actions press(input::Action a) {
	input::Actions out;
	out.set(static_cast<std::size_t>(a));
	return out;
}

// Steps until the screen reaches `frame`, with no keys; returns the frames that started a sound or a cry.
void runTo(apps::StarterScreen &s, std::uint32_t frame, const apps::StarterText &text,
		   std::vector<std::pair<std::uint32_t, std::uint16_t>> *sounds = nullptr) {
	while (s.frame < frame) {
		apps::stepStarter(s, {}, text);
		if (sounds != nullptr) {
			for (const std::uint16_t n : s.sounds) {
				sounds->emplace_back(s.frame - 1, n);
			}
		}
	}
}

// Steps one frame with a key.
void step(apps::StarterScreen &s, input::Action a, const apps::StarterText &text) { apps::stepStarter(s, press(a), text); }

apps::StarterText text() {
	apps::StarterText t;
	t.pages[apps::kStarterIntro] = 2;
	t.waitsAtEnd[apps::kStarterIntro] = true;
	return t;
}

// With no key the screen opens as the game's did (starter-screen.md, Timeline): black until the fade in from frame 27,
// the case's sound at 117 and its opening to 197, the camera from 201 to 213, and the first message at 229, where it
// waits.
void opening() {
	const auto t = text();
	apps::StarterScreen s;
	std::vector<std::pair<std::uint32_t, std::uint16_t>> sounds;
	runTo(s, 27, t, &sounds);
	PT_CHECK(s.fade == 16 && s.stage == StarterStage::Opening);
	runTo(s, 28, t, &sounds);
	PT_CHECK(s.fade == 13);
	runTo(s, 38, t, &sounds);
	PT_CHECK(s.fade == 0);
	runTo(s, 42, t, &sounds);
	PT_CHECK(s.stage == StarterStage::Wait);
	runTo(s, 118, t, &sounds);
	PT_CHECK(s.stage == StarterStage::Case && s.caseFrame == 0);
	runTo(s, 198, t, &sounds);
	PT_CHECK(s.stage == StarterStage::Camera && s.caseFrame == 40);
	runTo(s, 200, t, &sounds);
	PT_CHECK(s.stage == StarterStage::Camera && s.camera == 0);
	runTo(s, 202, t, &sounds);
	PT_CHECK(s.camera == 1);
	runTo(s, 214, t, &sounds);
	PT_CHECK(s.camera == 7);
	runTo(s, 229, t, &sounds);
	PT_CHECK(!s.message);
	runTo(s, 230, t, &sounds);
	PT_CHECK(s.stage == StarterStage::Intro && s.message == apps::kStarterIntro && s.page == 0);
	runTo(s, 2000, t, &sounds);
	PT_CHECK(s.stage == StarterStage::Intro && s.message == apps::kStarterIntro && s.page == 0);
	const std::pair<std::uint32_t, std::uint16_t> caseSound{117, apps::kCaseOpenSound};
	PT_CHECK(sounds.size() == 1 && sounds[0] == caseSound);
}

// A turns the first message's pages and opens the choice under entry 7; Left and Right stop at the ends; NO goes back
// to the choice; YES fades out and the screen is done with the cursor's ball.
void choosing() {
	const auto t = text();
	apps::StarterScreen s;
	runTo(s, 230, t);
	step(s, input::Action::Confirm, t);  // frame 230, kept for the tick at 231
	PT_CHECK(s.page == 0);
	runTo(s, 232, t);
	PT_CHECK(s.page == 1 && s.sounds.size() == 1);
	step(s, input::Action::Confirm, t);
	runTo(s, 234, t);
	PT_CHECK(s.message == apps::kStarterChoose && s.stage == StarterStage::Intro);
	runTo(s, 236, t);
	PT_CHECK(s.stage == StarterStage::Choose);
	step(s, input::Action::Left, t);
	runTo(s, 238, t);
	PT_CHECK(s.cursor == 0 && s.sounds.empty());
	step(s, input::Action::Right, t);
	runTo(s, 240, t);
	PT_CHECK(s.cursor == 1 && s.sounds == std::vector<std::uint16_t>{apps::kStarterMoveSound});
	step(s, input::Action::Up, t);
	step(s, input::Action::Cancel, t);
	PT_CHECK(s.stage == StarterStage::Choose && s.cursor == 1);
	step(s, input::Action::Confirm, t);  // frame 242: the tick at 243
	PT_CHECK(s.stage == StarterStage::Choose);
	step(s, input::Action::Down, t);
	PT_CHECK(s.stage == StarterStage::Zoom);
	std::optional<std::uint32_t> cried;
	while (s.stage == StarterStage::Zoom) {
		apps::stepStarter(s, {}, t);
		if (s.cry) {
			PT_CHECK(*s.cry == 390);
			cried = s.frame - 1;
		}
	}
	// The A at 243; the zoom's ticks from 245, the cry 6 ticks on, the YES/NO 10.
	PT_CHECK(cried == 257u && s.frame == 266 && s.stage == StarterStage::Ask && s.yesNo &&
			 s.message == apps::kStarterAsk + 1);
	step(s, input::Action::Down, t);
	runTo(s, 268, t);
	PT_CHECK(s.yesNoCursor == 1);
	step(s, input::Action::Confirm, t);
	runTo(s, 270, t);
	PT_CHECK(s.stage == StarterStage::ZoomBack && !s.yesNo && s.message == apps::kStarterChoose);
	runTo(s, 278, t);
	PT_CHECK(s.stage == StarterStage::Choose && s.cursor == 1);
	step(s, input::Action::Right, t);
	runTo(s, 280, t);
	step(s, input::Action::Right, t);
	runTo(s, 282, t);
	PT_CHECK(s.cursor == 2);
	step(s, input::Action::Confirm, t);
	runTo(s, 284, t);
	runTo(s, 306, t);
	PT_CHECK(s.stage == StarterStage::Ask && s.message == apps::kStarterAsk + 2);
	step(s, input::Action::Confirm, t);  // the tick at 307
	runTo(s, 308, t);
	PT_CHECK(s.stage == StarterStage::Closing && s.fade == 0);
	runTo(s, 314, t);
	PT_CHECK(s.fade == 2);
	runTo(s, 324, t);
	PT_CHECK(s.fade == 16 && s.stage == StarterStage::Closing);
	runTo(s, 326, t);
	PT_CHECK(s.stage == StarterStage::Done && s.cursor == 2);
}

// The same presses give the same screen, frame by frame.
void repeats() {
	const auto t = text();
	const auto run = [&] {
		apps::StarterScreen s;
		std::vector<apps::StarterScreen> out;
		for (std::uint32_t f = 0; f < 700; ++f) {
			apps::stepStarter(s, f % 37 == 0 ? press(f % 3 == 0 ? input::Action::Right : input::Action::Confirm) : input::Actions{}, t);
			out.push_back(s);
		}
		return out;
	};
	PT_CHECK(run() == run());
}

void camera() {
	apps::StarterScreen s;
	std::array<float, 3> target{};
	auto c = apps::starterCamera(s, target);
	PT_CHECK(target[2] == 0 && std::abs(c.offset[1] - 150) < 0.1f && std::abs(c.offset[2] - 259.8f) < 0.1f);
	s.camera = 7;
	c = apps::starterCamera(s, target);
	// Pitch 0xDC72 of 65536 is about 50.0 degrees down, at 200.
	PT_CHECK(target[2] == 36 && std::abs(c.offset[1] - 153.2f) < 0.3f && std::abs(c.offset[2] - 128.6f) < 0.3f);
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("starter_screen_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(render::Error{"no device"});
	PT_CHECK(renderer.has_value());
	if (!renderer) {
		return;
	}
	auto drawing = apps::StarterDrawing::create(*renderer, tree, nullptr);
	PT_CHECK(drawing.has_value());
	if (!drawing) {
		std::fprintf(stderr, "%s\n", drawing.error().message.c_str());
		return;
	}
	const apps::StarterText &t = (*drawing)->text();
	PT_CHECK(t.waitsAtEnd[apps::kStarterIntro] && !t.waitsAtEnd[apps::kStarterChoose]);
	// The intro's last page taken, the choice on the first ball, then the second, then its question: pictures to compare
	// with the game's (starter-screen.md, Checked), written to the folder PT_STARTER_PICTURES names.
	const char *folder = std::getenv("PT_STARTER_PICTURES");
	apps::StarterScreen s;
	runTo(s, 230, t);
	for (std::uint16_t p = 0; p < t.pages[apps::kStarterIntro]; ++p) {
		step(s, input::Action::Confirm, t);
		runTo(s, s.frame + 3, t);
	}
	runTo(s, s.frame + 8, t);
	PT_CHECK(s.stage == StarterStage::Choose);
	const auto picture = [&](const char *name) {
		auto scene = (*drawing)->scene(s, 256.0f / 192);
		PT_CHECK(scene.has_value() && !scene->main.batches.empty());
		auto drawn = scene ? renderer->render(*scene) : std::unexpected(render::Error{scene.error().message});
		PT_CHECK(drawn.has_value());
		(*drawing)->pictureEnded();
		if (folder == nullptr || !drawn) {
			return;
		}
		if (std::FILE *f = std::fopen((std::string(folder) + "/engine_" + name + ".ppm").c_str(), "wb")) {
			std::fprintf(f, "P6 %u %u 255\n", drawn->extent.width, drawn->extent.height);
			for (std::size_t i = 0; i < drawn->rgba.size(); i += 4) {
				std::fwrite(&drawn->rgba[i], 1, 3, f);
			}
			std::fclose(f);
		}
	};
	picture("choose0");
	step(s, input::Action::Right, t);
	runTo(s, s.frame + 3, t);
	picture("choose1");
	step(s, input::Action::Confirm, t);
	runTo(s, s.frame + 30, t);
	PT_CHECK(s.stage == StarterStage::Ask);
	picture("ask1");
}

}  // namespace

int main() {
	opening();
	choosing();
	repeats();
	camera();
	playersRom();
	return test::finish("starter_screen_test");
}
