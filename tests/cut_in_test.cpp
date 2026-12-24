// 197's cut-in (docs/design/field-moves.md): the window and the Pokémon where the harness logged them, frame by frame,
// and its pictures from the ROM. With PT_CUTIN_PICTURES, the pictures at frames 20 to 120 to compare with the game's,
// clear pixels written magenta.

#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "apps/cut_in.h"
#include "rom_fixture.h"

using namespace pt;

namespace {

struct Logged {
	std::uint16_t frame;
	std::int32_t x1, y1, y2, pokemonX;
};

// tools/harness/cutin_check.py's log, at the frames the cut-in changes.
constexpr Logged kLogged[] = {
	{5, 254, 95, 97, 296},  {7, 190, 95, 97, 296},  {11, 62, 95, 97, 296},  {13, 0, 95, 97, 296},
	{15, 0, 93, 99, 296},   {23, 0, 65, 127, 296},  {25, 0, 56, 136, 296},  {55, 0, 56, 136, 296},
	{57, 0, 56, 136, 232},  {59, 0, 56, 136, 168},  {61, 0, 56, 136, 192},  {63, 0, 56, 136, 160},
	{71, 0, 56, 136, 130},  {73, 0, 56, 136, 128},  {89, 0, 56, 136, 128},  {91, 0, 56, 136, 126},
	{101, 0, 56, 136, 2},   {103, 0, 56, 136, -62}, {105, 0, 57, 135, -62}, {111, 0, 84, 108, -62},
};

void motion() {
	const apps::CutInLook before = apps::cutInLook(4);
	PT_CHECK(before.x1 >= before.x2);
	for (const Logged &l : kLogged) {
		for (const std::uint16_t f : {l.frame, static_cast<std::uint16_t>(l.frame + 1)}) {
			const apps::CutInLook look = apps::cutInLook(f);
			const bool ok = look.x1 == l.x1 && look.x2 == 255 && look.y1 == l.y1 && look.y2 == l.y2 &&
							(!look.sprites || look.pokemonX == l.pokemonX);
			if (!ok) {
				std::printf("frame %u: window %d-%d, %d-%d, Pokémon at %d\n", f, look.x1, look.x2, look.y1, look.y2,
							look.pokemonX);
			}
			PT_CHECK(ok);
		}
	}
	PT_CHECK(apps::cutInLook(25).figureFrame == 0u);
	PT_CHECK(apps::cutInLook(30).figureFrame == 2u);
	PT_CHECK(apps::cutInLook(24).figureFrame == std::nullopt);
	// The window reaches rows 88-104 at frame 113, and the screen shows nothing of it after.
	const apps::CutInLook gone = apps::cutInLook(113);
	PT_CHECK(!gone.sprites);
	PT_CHECK(gone.x1 >= gone.x2 || gone.y1 >= gone.y2);
}

void write(const std::string &path, const render::Picture &p) {
	if (std::FILE *f = std::fopen(path.c_str(), "wb")) {
		std::fprintf(f, "P6 %u %u 255\n", p.extent.width, p.extent.height);
		for (std::size_t i = 0; i < p.rgba.size(); i += 4) {
			const std::uint8_t clear[3] = {255, 0, 255};
			std::fwrite(p.rgba[i + 3] == 0 ? clear : &p.rgba[i], 1, 3, f);
		}
		std::fclose(f);
	}
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("cut_in_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	for (const bool girl : {false, true}) {
		auto art = apps::readCutInArt(*image, tree, girl);
		PT_CHECK(art.has_value());
		if (!art) {
			std::printf("%s\n", art.error().message.c_str());
			return;
		}
	}
	auto art = apps::readCutInArt(*image, tree, false);
	auto turtwig = assets::pokemonSprite(tree, {387, false, false, false});
	PT_CHECK(turtwig.has_value());
	if (!art || !turtwig) {
		return;
	}
	// Inside the open window the band is opaque; outside it is clear.
	const render::Picture open = apps::cutInPicture(*art, apps::cutInLook(40), *turtwig);
	PT_CHECK(open.rgba[(std::size_t{96} * 256 + 10) * 4 + 3] == 255);
	PT_CHECK(open.rgba[(std::size_t{20} * 256 + 10) * 4 + 3] == 0);
	// While the Pokémon stands in the middle (kLogged), one of each kind of file shows: pl_pokegra's, a species with
	// forms, and Spinda.
	constexpr std::uint16_t kStands = 80;
	const render::Picture without = apps::cutInPicture(*art, apps::cutInLook(kStands), {});
	for (const std::uint16_t species : std::array<std::uint16_t, 4>{387, 351, 487, 327}) {
		const auto shown = assets::spriteOrClear(tree, {.species = species});
		PT_CHECK(apps::cutInPicture(*art, apps::cutInLook(kStands), shown).rgba != without.rgba);
	}
	if (const char *folder = std::getenv("PT_CUTIN_PICTURES")) {
		for (std::uint16_t f = 20; f <= 120; f += 2) {
			char name[32];
			std::snprintf(name, sizeof name, "/e%03u.ppm", f);
			write(folder + std::string(name), apps::cutInPicture(*art, apps::cutInLook(f), *turtwig));
		}
	}
}

}  // namespace

int main() {
	motion();
	playersRom();
	return test::finish("cut_in_test");
}
