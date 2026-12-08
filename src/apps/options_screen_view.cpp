// The options screen from the player's ROM (docs/design/options.md), for checking against the game's.
//
// usage: options_screen_view [--rom ROM] --picture OUT.ppm [--word W] [--keys K]
//   --word  the options word the screen opens with; 1 by default
//   --keys  keys pressed in turn, 30 frames apart, 30 frames stepped after the last (as options_picture.py): u d l r a b (Up, Down, Left, Right, Confirm, Cancel); . is a wait
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>

#include "apps/options_screen.h"
#include "rom/rom.h"

using namespace pt;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "options_screen_view: %s\n", message.c_str());
	return 1;
}

}  // namespace

int main(int argc, char **argv) {
	std::string romPath = std::getenv("PT_ROM") != nullptr ? std::getenv("PT_ROM") : "";
	std::string picture, keys;
	std::uint16_t word = sim::options::kNewGameWord;
	for (int i = 1; i + 1 < argc; i += 2) {
		const std::string_view arg = argv[i];
		const std::string value = argv[i + 1];
		if (arg == "--rom") {
			romPath = value;
		} else if (arg == "--picture") {
			picture = value;
		} else if (arg == "--word") {
			word = static_cast<std::uint16_t>(std::strtoul(value.c_str(), nullptr, 0));
		} else if (arg == "--keys") {
			keys = value;
		} else {
			return fail("unknown option " + std::string(arg));
		}
	}
	if (romPath.empty() || picture.empty()) {
		return fail("give --picture, and --rom or PT_ROM");
	}
	auto image = rom::Image::load(romPath);
	if (!image) {
		return fail(image.error().message);
	}
	const fs::Tree tree(*image);
	auto art = apps::readOptionsArt(tree);
	if (!art) {
		return fail(art.error().message);
	}
	apps::OptionsScreen screen = apps::openOptionsScreen(word);
	for (const char k : keys) {
		using input::Action;
		if (k == '.') {
			for (int f = 0; f < 30; ++f) {
				apps::stepOptionsScreen(screen, {});
			}
			continue;
		}
		const Action a = k == 'u' ? Action::Up : k == 'd' ? Action::Down : k == 'l' ? Action::Left : k == 'r' ? Action::Right
					   : k == 'a' ? Action::Confirm : Action::Cancel;
		input::Actions pressed;
		pressed.set(static_cast<std::size_t>(a));
		apps::stepOptionsScreen(screen, pressed);
		for (int f = 1; f < 30; ++f) {
			apps::stepOptionsScreen(screen, {});
		}
	}
	for (int f = 0; f < 30; ++f) {
		apps::stepOptionsScreen(screen, {});
	}
	std::printf("word %#x\n", apps::optionsWordAfter(screen, word));
	const render::Picture drawn = apps::optionsPicture(*art, screen);
	std::ofstream out(picture, std::ios::binary);
	out << "P6\n" << drawn.extent.width << " " << drawn.extent.height << "\n255\n";
	for (std::size_t k = 0; k < drawn.rgba.size(); k += 4) {
		out.write(reinterpret_cast<const char *>(&drawn.rgba[k]), 3);
	}
	return out ? 0 : fail("cannot write " + picture);
}
