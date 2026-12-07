// A battle's picture from the player's ROM (docs/design/battle-view.md), for comparing with the game's:
// tools/harness/view_battle_picture.py.
//
// usage: pt_battle_view [--rom ROM] --picture OUT.ppm --player SPECIES --enemy SPECIES [--background N] [--time N]
//                       [--female-player] [--female-enemy] [--shiny-player] [--shiny-enemy] [--sprites-only]
//   --rom         the player's ROM; PT_ROM by default
//   --picture     writes the DS's main screen as a PPM picture
//   --player      the player's Pokémon, drawn from behind; --enemy the other side's, from the front
//   --background  the battle background, 0 by default; --time its time of day, 0-2
//   --sprites-only  the sprites alone, magenta where they are clear

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>

#include "apps/battle_view.h"
#include "fs/tree.h"
#include "rom/rom.h"

using namespace pt;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_battle_view: %s\n", message.c_str());
	return 1;
}

}  // namespace

int main(int argc, char **argv) {
	std::string romPath = std::getenv("PT_ROM") != nullptr ? std::getenv("PT_ROM") : "";
	std::string picture;
	assets::SpriteChoice player{.back = true}, enemy{};
	unsigned long background = 0, time = 0;
	bool spritesOnly = false;
	for (int i = 1; i < argc; ++i) {
		const std::string_view arg = argv[i];
		if (arg == "--sprites-only") {
			spritesOnly = true;
			continue;
		}
		if (arg == "--female-player" || arg == "--female-enemy" || arg == "--shiny-player" || arg == "--shiny-enemy") {
			assets::SpriteChoice &c = arg.ends_with("player") ? player : enemy;
			(arg.starts_with("--female") ? c.female : c.shiny) = true;
			continue;
		}
		if (i + 1 >= argc) {
			return fail(std::string(arg) + " needs a value; see the usage at the top of pt_battle_view.cpp");
		}
		const std::string value = argv[++i];
		const unsigned long number = std::strtoul(value.c_str(), nullptr, 10);
		if (arg == "--rom") {
			romPath = value;
		} else if (arg == "--picture") {
			picture = value;
		} else if (arg == "--player") {
			player.species = static_cast<std::uint16_t>(number);
		} else if (arg == "--enemy") {
			enemy.species = static_cast<std::uint16_t>(number);
		} else if (arg == "--background") {
			background = number;
		} else if (arg == "--time") {
			time = number;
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
	auto ground = assets::battleBackground(tree, static_cast<std::uint16_t>(background), static_cast<std::uint8_t>(time));
	auto back = assets::pokemonSprite(tree, player);
	auto front = assets::pokemonSprite(tree, enemy);
	if (!ground || !back || !front) {
		return fail(!ground ? ground.error().message : !back ? back.error().message : front.error().message);
	}
	if (spritesOnly) {
		// Magenta: no 15-bit colour of the game is shown as exactly this.
		for (std::size_t k = 0; k < ground->rgba.size(); k += 4) {
			ground->rgba[k] = ground->rgba[k + 2] = 255;
			ground->rgba[k + 1] = 0;
		}
	}
	const render::Picture drawn = apps::battlePicture({std::move(*ground), {std::move(*back), std::move(*front)}});
	std::ofstream out(picture, std::ios::binary);
	out << "P6\n" << drawn.extent.width << " " << drawn.extent.height << "\n255\n";
	for (std::size_t k = 0; k < drawn.rgba.size(); k += 4) {
		out.write(reinterpret_cast<const char *>(&drawn.rgba[k]), 3);
	}
	return out ? 0 : fail("cannot write " + picture);
}
