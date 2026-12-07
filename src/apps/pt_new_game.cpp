// A new game's two save blocks as the engine builds them (docs/re/new-game.md), for comparing with the game's.
//
// usage: pt_new_game [--rom ROM] --out FILE [--clock YEAR,MONTH,DAY,HOUR,MINUTE,SECOND]
//   --rom      the player's ROM; PT_ROM by default
//   --out      block 0 (0xCF18 bytes) then block 1 (0x121C8 bytes), footers left out
//   --clock    the clock when the new game starts; 2026,1,1,12,0,0 by default
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#include "sim/new_game.h"

using namespace pt;

namespace {

int fail(const std::string &message) {
	std::fprintf(stderr, "pt_new_game: %s\n", message.c_str());
	return 1;
}

}  // namespace

int main(int argc, char **argv) {
	const char *env = std::getenv("PT_ROM");
	std::string romPath = env ? env : "", outPath;
	sim::new_game::Clock clock;
	for (int i = 1; i < argc; ++i) {
		const std::string_view arg = argv[i];
		if (i + 1 >= argc) {
			return fail("option " + std::string(arg) + " needs a value");
		}
		const std::string value = argv[++i];
		if (arg == "--rom") {
			romPath = value;
		} else if (arg == "--out") {
			outPath = value;
		} else if (arg == "--clock") {
			std::vector<unsigned long> v;
			for (std::size_t from = 0;;) {
				const std::size_t comma = value.find(',', from);
				v.push_back(std::strtoul(value.substr(from, comma - from).c_str(), nullptr, 10));
				if (comma == std::string::npos) {
					break;
				}
				from = comma + 1;
			}
			if (v.size() != 6 || v[0] < 2000 || v[0] > 2099) {
				return fail("--clock takes YEAR,MONTH,DAY,HOUR,MINUTE,SECOND, the year 2000-2099");
			}
			clock = {static_cast<std::uint16_t>(v[0]), static_cast<std::uint8_t>(v[1]), static_cast<std::uint8_t>(v[2]),
					 static_cast<std::uint8_t>(v[3]), static_cast<std::uint8_t>(v[4]), static_cast<std::uint8_t>(v[5])};
		} else {
			return fail("unknown option " + std::string(arg));
		}
	}
	if (romPath.empty() || outPath.empty()) {
		return fail("give --rom ROM (or PT_ROM) and --out FILE");
	}
	auto image = rom::Image::load(romPath);
	if (!image) {
		return fail(image.error().message);
	}
	const fs::Tree tree(*image);
	auto tables = sim::new_game::readRomTables(tree);
	if (!tables) {
		return fail(tables.error().message);
	}
	const auto blocks = sim::new_game::freshBlocks(*tables, clock);
	std::ofstream out(outPath, std::ios::binary);
	out.write(reinterpret_cast<const char *>(blocks.block0.data()), static_cast<std::streamsize>(blocks.block0.size()));
	out.write(reinterpret_cast<const char *>(blocks.block1.data()), static_cast<std::streamsize>(blocks.block1.size()));
	return out ? 0 : fail("cannot write " + outPath);
}
