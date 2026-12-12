// The ROM remembered for a run without --rom (docs/design/release.md, The ROM): kept and read back in a
// folder made for the test; a path to nothing, an empty file or no file is not remembered.

#include <filesystem>
#include <fstream>

#include "apps/rom_pick.h"
#include "rom_fixture.h"

namespace {

namespace fs = std::filesystem;

void remembered() {
	const fs::path folder = fs::temp_directory_path() / "pt_rom_pick_test";
	fs::remove_all(folder);
	const fs::path config = folder / "config";
	PT_CHECK(!pt::apps::rememberedRom(config));  // no folder yet
	const fs::path rom = folder / "game.nds";
	PT_CHECK(pt::apps::rememberRom(config, rom).has_value());  // the folder is made
	PT_CHECK(!pt::apps::rememberedRom(config));               // a path to nothing
	std::ofstream(rom) << "x";
	PT_CHECK(pt::apps::rememberedRom(config) == rom);
	const fs::path other = folder / "other game.nds";
	std::ofstream(other) << "x";
	PT_CHECK(pt::apps::rememberRom(config, other).has_value());  // replaced, spaces kept
	PT_CHECK(pt::apps::rememberedRom(config) == other);
	std::ofstream(config / pt::apps::kRomPathFile, std::ios::trunc);
	PT_CHECK(!pt::apps::rememberedRom(config));  // an empty file
	fs::remove_all(folder);
}

}  // namespace

int main() {
	remembered();
	return pt::test::finish("rom_pick_test");
}
