// Starts a new game as pt_play --new-game does, without a window, and writes the save play makes of it: the new
// game's file (sim::new_game::newGameFile at its default clock), script 9600, an optional walk, then Game::saveBytes
// (docs/re/new-game.md, A file to start from). tools/harness/save_new_game_load.py loads the file in the game.
//
// usage: pt_new_save ROM OUT [--name LETTERS] [--girl] [--down FRAMES] [--rules DIR] [--file]
//   --name   1 to 7 capitals A-Z (default A);  --girl  the girl
//   --file   write the new game's file itself, before play
//   --down   frames of the pad held down before the save (default 0)
//   --rules  the field rules' folder (default scripts/field)
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "apps/play.h"
#include "fs/tree.h"
#include "sim/new_game.h"

using namespace pt;

namespace {

constexpr std::uint16_t kCapitalA = 0x12B;  // "A"; the capitals follow in order (text.md, Characters)
constexpr std::size_t kNameLength = 7;

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_new_save: %s\n", message.c_str());
	return 1;
}

}  // namespace

int main(int argc, char **argv) {
	if (argc < 3) {
		return fail("usage: pt_new_save ROM OUT [--name LETTERS] [--girl] [--down FRAMES] [--rules DIR] [--file]");
	}
	sim::new_game::Player player{.name = {kCapitalA}};
	int down = 0;
	bool fileOnly = false;
	apps::PlayOptions options;
	for (int i = 3; i < argc; ++i) {
		const std::string_view arg = argv[i];
		const bool valued = arg == "--name" || arg == "--down" || arg == "--rules";
		if (valued && i + 1 >= argc) {
			return fail(std::string(arg) + " needs a value");
		}
		if (arg == "--girl") {
			player.girl = true;
		} else if (arg == "--file") {
			fileOnly = true;
		} else if (arg == "--name") {
			const std::string_view value = argv[++i];
			player.name.clear();
			for (const char c : value) {
				if (c < 'A' || c > 'Z' || player.name.size() == kNameLength) {
					return fail("--name takes 1 to 7 capitals A-Z");
				}
				player.name.push_back(static_cast<std::uint16_t>(kCapitalA + (c - 'A')));
			}
			if (player.name.empty()) {
				return fail("--name takes 1 to 7 capitals A-Z");
			}
		} else if (arg == "--down") {
			down = std::atoi(argv[++i]);
		} else if (arg == "--rules") {
			options.rules = argv[++i];
		} else {
			return fail("unknown option " + std::string(arg));
		}
	}
	auto image = rom::Image::load(argv[1]);
	if (!image) {
		return fail(image.error().message);
	}
	const fs::Tree tree(*image);
	auto tables = sim::new_game::readRomTables(tree);
	auto file = tables ? sim::new_game::newGameFile(*tables, {}, player) : std::unexpected(tables.error());
	auto save = file ? formats::readSave(*file) : std::unexpected(file.error());
	if (!save) {
		return fail("the new game's file: " + save.error().message);
	}
	if (fileOnly) {
		std::ofstream out(argv[2], std::ios::binary);
		out.write(reinterpret_cast<const char *>(file->data()), static_cast<std::streamsize>(file->size()));
		return out ? 0 : fail(std::string("cannot write ") + argv[2]);
	}
	if (auto started = apps::startFromSave(*save, options); !started) {
		return fail(started.error().message);
	}
	options.saveFile = *file;
	options.newGame = true;
	auto game = apps::Game::create(*image, options);
	if (!game) {
		return fail(game.error().message);
	}
	for (int f = 0; f < down; ++f) {
		if (auto stepped = (*game)->step({.dz = 1}); !stepped) {
			return fail(stepped.error().message);
		}
	}
	auto bytes = (*game)->saveBytes();
	if (!bytes) {
		return fail(bytes.error().message);
	}
	std::ofstream out(argv[2], std::ios::binary);
	out.write(reinterpret_cast<const char *>(bytes->data()), static_cast<std::streamsize>(bytes->size()));
	if (!out) {
		return fail(std::string("cannot write ") + argv[2]);
	}
	const auto &s = (*game)->state();
	std::printf("pt_new_save: saved at zone %u (%d, %d) into %s\n", s.zone, s.x, s.z, argv[2]);
	return 0;
}
