// The Pokédex's list page from the player's ROM (docs/design/pokedex-screen.md), for comparing with the game's.
//
// usage: dex_screen_view [--rom ROM] --picture OUT.ppm [--seen A,B,...] [--caught A,B,...] [--cursor N] [--national 1]
//   --rom      the player's ROM; PT_ROM by default
//   --seen     the species seen, by national number; --caught ones count as seen too
//   --cursor   the row the cursor is on; 0 by default
//   --national the national order; the regional one by default
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>

#include "apps/dex_screen.h"
#include "rom/rom.h"

using namespace pt;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "dex_screen_view: %s\n", message.c_str());
	return 1;
}

void markAll(sim::dex::Bits &bits, const std::string &list) {
	std::size_t at = 0;
	while (at < list.size()) {
		const std::size_t comma = std::min(list.find(',', at), list.size());
		sim::dex::mark(bits, static_cast<std::uint16_t>(std::atoi(list.substr(at, comma - at).c_str())));
		at = comma + 1;
	}
}

}  // namespace

int main(int argc, char **argv) {
	std::string romPath = std::getenv("PT_ROM") != nullptr ? std::getenv("PT_ROM") : "";
	std::string picture;
	sim::dex::Bits seen{}, caught{};
	std::uint16_t cursor = 0;
	bool national = false;
	for (int i = 1; i + 1 < argc; i += 2) {
		const std::string_view arg = argv[i];
		const std::string value = argv[i + 1];
		if (arg == "--rom") {
			romPath = value;
		} else if (arg == "--picture") {
			picture = value;
		} else if (arg == "--seen") {
			markAll(seen, value);
		} else if (arg == "--caught") {
			markAll(seen, value);
			markAll(caught, value);
		} else if (arg == "--cursor") {
			cursor = static_cast<std::uint16_t>(std::atoi(value.c_str()));
		} else if (arg == "--national") {
			national = value != "0";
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
	auto art = apps::readDexArt(tree);
	if (!art) {
		return fail(art.error().message);
	}
	auto screen = apps::openDexScreen(*art, seen, caught, national);
	if (!screen) {
		return fail(screen.error().message);
	}
	if (!screen->listing.rows.empty()) {
		screen->cursor = std::min<std::uint16_t>(cursor, static_cast<std::uint16_t>(screen->listing.rows.size() - 1));
	}
	const render::Picture drawn = apps::dexListPicture(*art, *screen);
	std::ofstream out(picture, std::ios::binary);
	out << "P6\n" << drawn.extent.width << " " << drawn.extent.height << "\n255\n";
	for (std::size_t k = 0; k < drawn.rgba.size(); k += 4) {
		out.write(reinterpret_cast<const char *>(&drawn.rgba[k]), 3);
	}
	return out ? 0 : fail("cannot write " + picture);
}
