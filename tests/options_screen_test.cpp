// The options screen (docs/design/options.md): rows and choices wrapping, leaving with and without changes, the
// question's timing at each text speed, YES/NO and the sounds; with PT_ROM, its art and pictures.
// tools/harness/options_picture.py compares the pictures with the game's.

#include <cstdio>
#include <cstdlib>

#include <algorithm>

#include "apps/naming_screen.h"
#include "apps/options_screen.h"
#include "rom_fixture.h"

using namespace pt;
using sim::options::Row;
using Sounds = std::vector<std::uint16_t>;

namespace {

input::Actions press(input::Action a) {
	input::Actions out;
	out.set(static_cast<std::size_t>(a));
	return out;
}

void wraps() {
	using input::Action;
	apps::OptionsScreen s = apps::openOptionsScreen(sim::options::kNewGameWord);
	apps::stepOptionsScreen(s, press(Action::Up));
	PT_CHECK(s.row == 6 && s.sounds == Sounds{apps::kOptionsMoveSound});
	apps::stepOptionsScreen(s, press(Action::Down));
	PT_CHECK(s.row == 0);
	apps::stepOptionsScreen(s, press(Action::Right));
	apps::stepOptionsScreen(s, press(Action::Right));
	PT_CHECK(s.now.at(Row::TextSpeed) == 0 && s.sounds == Sounds{apps::kOptionsMoveSound});
	apps::stepOptionsScreen(s, press(Action::Left));
	PT_CHECK(s.now.at(Row::TextSpeed) == 2);
	// The frame row wraps over its 20 frames; Close has no choices.
	s.row = static_cast<std::uint8_t>(Row::Frame);
	apps::stepOptionsScreen(s, press(Action::Left));
	PT_CHECK(s.now.at(Row::Frame) == 19);
	s.row = static_cast<std::uint8_t>(Row::Close);
	const auto before = s.now;
	apps::stepOptionsScreen(s, press(Action::Right));
	PT_CHECK(s.now == before && s.sounds.empty());
}

void leaveUnchanged() {
	using input::Action;
	apps::OptionsScreen s = apps::openOptionsScreen(0x4ED2);
	apps::stepOptionsScreen(s, press(Action::Right));
	apps::stepOptionsScreen(s, press(Action::Left));
	apps::stepOptionsScreen(s, press(Action::Cancel));
	PT_CHECK(s.kept == false && !s.question && s.sounds == Sounds{apps::kOptionsMoveSound});
	PT_CHECK(apps::optionsWordAfter(s, 0x4ED2) == 0x4ED2);
	s = apps::openOptionsScreen(0x4ED2);
	s.row = static_cast<std::uint8_t>(Row::Close);
	apps::stepOptionsScreen(s, press(Action::Confirm));
	PT_CHECK(s.kept == false);
}

// Item asks for the engine's controls screen and changes nothing else; not while the question is out.
void controlsAsked() {
	using input::Action;
	apps::OptionsScreen s = apps::openOptionsScreen(sim::options::kNewGameWord);
	const auto before = s;
	apps::stepOptionsScreen(s, press(Action::Item));
	PT_CHECK(s.controlsAsked && s.now == before.now && s.row == before.row && !s.kept && s.sounds.empty());
	s.controlsAsked = false;
	s.now.values[static_cast<std::size_t>(Row::Sound)] = 1;
	apps::stepOptionsScreen(s, press(Action::Cancel));
	apps::stepOptionsScreen(s, press(Action::Item));
	PT_CHECK(s.question && !s.controlsAsked);
}

// The question prints 32 letters at the chosen speed; YES/NO comes 7 frames after (39, 135 and 263 frames from B;
// the game measured 39, 136 and 263).
void questionTiming() {
	using input::Action;
	for (const auto &[speed, frames] : {std::pair{2, 39}, {1, 135}, {0, 263}}) {
		apps::OptionsScreen s = apps::openOptionsScreen(1);
		s.now.values[static_cast<std::size_t>(Row::TextSpeed)] = static_cast<std::uint8_t>(speed);
		s.now.values[static_cast<std::size_t>(Row::Sound)] = 1;
		apps::stepOptionsScreen(s, press(Action::Cancel));
		PT_CHECK(s.question == 0 && !s.asking && s.sounds.empty());
		int n = 0;
		while (!s.asking && n < 1000) {
			apps::stepOptionsScreen(s, press(Action::Confirm));  // keys wait while it prints
			++n;
		}
		PT_CHECK(n == frames && s.asking == 0 && !s.kept);
	}
}

void answers() {
	using input::Action;
	const auto asked = [] {
		apps::OptionsScreen s = apps::openOptionsScreen(1);
		s.row = static_cast<std::uint8_t>(Row::Frame);
		apps::stepOptionsScreen(s, press(Action::Right));
		apps::stepOptionsScreen(s, press(Action::Cancel));
		while (!s.asking) {
			apps::stepOptionsScreen(s, {});
		}
		return s;
	};
	apps::OptionsScreen s = asked();
	apps::stepOptionsScreen(s, press(Action::Up));  // no wrap, no sound
	PT_CHECK(s.asking == 0 && s.sounds.empty());
	apps::stepOptionsScreen(s, press(Action::Confirm));
	PT_CHECK(s.kept == true && (s.sounds == Sounds{apps::kOptionsMoveSound, apps::kOptionsKeepSound}));
	PT_CHECK(apps::optionsWordAfter(s, 0x8001) == (0x8001 | 1 << 10));
	s = asked();
	apps::stepOptionsScreen(s, press(Action::Down));
	PT_CHECK(s.asking == 1 && s.sounds == Sounds{apps::kOptionsMoveSound});
	apps::stepOptionsScreen(s, press(Action::Down));
	PT_CHECK(s.asking == 1 && s.sounds.empty());
	apps::stepOptionsScreen(s, press(Action::Confirm));
	PT_CHECK(s.kept == false && s.sounds == Sounds{apps::kOptionsMoveSound});
	PT_CHECK(apps::optionsWordAfter(s, 1) == 1);
	s = asked();
	apps::stepOptionsScreen(s, press(Action::Cancel));
	PT_CHECK(s.kept == false && s.sounds == Sounds{apps::kOptionsMoveSound});
	apps::stepOptionsScreen(s, press(Action::Confirm));  // closed: nothing more
	PT_CHECK(s.sounds.empty());
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("options_screen_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	auto art = apps::readOptionsArt(fs::Tree(*image));
	PT_CHECK(art.has_value());
	if (!art) {
		return;
	}
	apps::OptionsScreen s = apps::openOptionsScreen(1);
	const render::Picture first = apps::optionsPicture(*art, s);
	PT_CHECK(first.extent.width == 256 && first.extent.height == 192 && first.rgba.size() == 256 * 192 * 4);
	s.row = static_cast<std::uint8_t>(Row::Frame);
	const render::Picture moved = apps::optionsPicture(*art, s);
	s.now.values[static_cast<std::size_t>(Row::Frame)] = 3;
	const render::Picture framed = apps::optionsPicture(*art, s);
	PT_CHECK(first.rgba != moved.rgba && moved.rgba != framed.rgba);
	s.question = 0;
	s.asking = 1;
	PT_CHECK(apps::optionsPicture(*art, s).rgba != framed.rgba);
	// The hint is drawn at the title bar's right end, and only there.
	apps::OptionsScreen plain = apps::openOptionsScreen(1), hinted = plain;
	hinted.hint = {*apps::typedCode('Y'), *apps::typedCode(' '), *apps::typedCode('C')};
	const render::Picture a = apps::optionsPicture(*art, plain), b = apps::optionsPicture(*art, hinted);
	std::size_t differ = 0, outside = 0;
	for (std::uint32_t y = 0; y < 192; ++y) {
		for (std::uint32_t x = 0; x < 256; ++x) {
			const std::size_t at = (y * 256 + x) * 4;
			if (!std::equal(a.rgba.begin() + static_cast<std::ptrdiff_t>(at), a.rgba.begin() + static_cast<std::ptrdiff_t>(at + 4),
							b.rgba.begin() + static_cast<std::ptrdiff_t>(at))) {
				++differ;
				outside += y >= 16 || x < 192 ? 1 : 0;
			}
		}
	}
	PT_CHECK(differ > 0 && outside == 0);
}

}  // namespace

int main() {
	wraps();
	leaveUnchanged();
	questionTiming();
	answers();
	controlsAsked();
	playersRom();
	return test::finish("options_screen_test");
}
