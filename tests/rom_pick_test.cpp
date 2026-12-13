// The ROM remembered for a run without --rom (docs/design/release.md, The ROM): kept and read back in a
// folder made for the test; a path to nothing, an empty file or no file is not remembered. And the search before the
// dialog: synthetic images in made-up folders, where only the supported game's header is taken.

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string_view>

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

// The header of a synthetic image with `gameCode`, or `bytes` of it when fewer: the search reads only that much.
void writeImage(const fs::path &path, std::string_view gameCode, std::size_t bytes = SIZE_MAX) {
	const pt::test::Blob image = pt::test::buildRom({}, {}, gameCode).image;
	std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char *>(image.data()),
	                                            static_cast<std::streamsize>(std::min(bytes, image.size())));
}

void found() {
	const fs::path folder = fs::temp_directory_path() / "pt_rom_find_test";
	fs::remove_all(folder);
	const fs::path home = folder / "home";
	const fs::path media = folder / "media";
	fs::create_directories(home / "Downloads");
	fs::create_directories(media / "deck" / "card" / "Emulation" / "roms" / "nds");
	PT_CHECK(!pt::apps::findRom(pt::apps::romFolders(home, media)));  // nothing there, and folders that are missing
	writeImage(home / "Downloads" / "a other game.nds", "ABCE");      // another game
	writeImage(home / "Downloads" / "b cut short.nds", "CPUE", 0x100);  // shorter than a header
	writeImage(home / "Downloads" / "c not a rom.txt", "CPUE");        // not named .nds
	PT_CHECK(!pt::apps::findRom(pt::apps::romFolders(home, media)));
	writeImage(home / "Downloads" / "d platinum.NDS", "CPUE");
	PT_CHECK(pt::apps::findRom(pt::apps::romFolders(home, media)) == home / "Downloads" / "d platinum.NDS");
	const fs::path card = media / "deck" / "card" / "Emulation" / "roms" / "nds" / "platinum.nds";
	writeImage(card, "CPUE");
	PT_CHECK(pt::apps::findRom(pt::apps::romFolders(home, media)) == card);  // EmuDeck's folder comes first
	const fs::path config = folder / "config";
	PT_CHECK(pt::apps::pickRom(config, pt::apps::romFolders(home, media)) == card);
	PT_CHECK(pt::apps::rememberedRom(config) == card);  // and is remembered
	fs::remove_all(folder);
}

}  // namespace

int main() {
	remembered();
	found();
	return pt::test::finish("rom_pick_test");
}
