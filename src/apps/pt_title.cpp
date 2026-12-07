// The title screen's top screen from the player's ROM (docs/design/title-screen.md), for comparing with the game's.
//
// usage: pt_title [--rom ROM] --picture OUT.ppm [--frame N]
//   --rom      the player's ROM; PT_ROM by default
//   --frame    frames since the title appeared; 0 by default
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>

#include "apps/title_screen.h"

using namespace pt;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_title: %s\n", message.c_str());
	return 1;
}

}  // namespace

int main(int argc, char **argv) {
	const char *env = std::getenv("PT_ROM");
	std::string romPath = env ? env : "", picture;
	std::uint32_t frame = 0;
	for (int i = 1; i < argc; ++i) {
		const std::string_view arg = argv[i];
		if (i + 1 >= argc) {
			return fail("option " + std::string(arg) + " needs a value");
		}
		const std::string value = argv[++i];
		if (arg == "--rom") {
			romPath = value;
		} else if (arg == "--picture") {
			picture = value;
		} else if (arg == "--frame") {
			frame = static_cast<std::uint32_t>(std::strtoul(value.c_str(), nullptr, 10));
		} else {
			return fail("unknown option " + std::string(arg));
		}
	}
	if (romPath.empty() || picture.empty()) {
		return fail("give --rom ROM (or PT_ROM) and --picture OUT.ppm");
	}
	auto image = rom::Image::load(romPath);
	if (!image) {
		return fail(image.error().message);
	}
	const fs::Tree tree(*image);
	auto art = apps::readTitleArt(tree);
	if (!art) {
		return fail(art.error().message);
	}
	const render::Picture drawn = apps::titlePicture(*art, frame);
	std::ofstream out(picture, std::ios::binary);
	out << "P6\n" << drawn.extent.width << " " << drawn.extent.height << "\n255\n";
	for (std::size_t k = 0; k < drawn.rgba.size(); k += 4) {
		out.write(reinterpret_cast<const char *>(&drawn.rgba[k]), 3);
	}
	return out ? 0 : fail("cannot write " + picture);
}
