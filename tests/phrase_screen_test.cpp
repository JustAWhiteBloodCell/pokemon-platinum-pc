// Command 782's phrase screen (docs/design/field-menus.md, The phrase screen): with PT_ROM, its art read from the
// player's ROM and drawn, and with PT_PHRASE_PICTURES the "open" case's screens written there for tools/harness/menu_phrase.py.
#include <cstdio>
#include <cstdlib>
#include <string>

#include "apps/phrase_screen.h"
#include "rom_fixture.h"

namespace {

using namespace pt;

void write(const char *folder, const char *name, const render::Picture &p) {
	if (std::FILE *f = std::fopen((std::string(folder) + "/" + name + ".ppm").c_str(), "wb")) {
		std::fprintf(f, "P6 %u %u 255\n", p.extent.width, p.extent.height);
		for (std::size_t i = 0; i < p.rgba.size(); i += render::kRgbaBytes) {
			std::fwrite(&p.rgba[i], 1, render::kColorChannels, f);
		}
		std::fclose(f);
	}
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("phrase_screen_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto art = apps::readPhraseArt(tree);
	PT_CHECK(art.has_value());
	if (!art) {
		std::fprintf(stderr, "%s\n", art.error().message.c_str());
		return;
	}
	PT_CHECK(art->list.width == 512 && art->list.height == 256 && art->frame.width == 256 && art->frame.height == 256);
	// The groups menu_phrase.py's save shows: STATUS to FEELINGS, and UNION.
	apps::PhraseView view;
	for (const std::size_t g : {4u, 5u, 6u, 7u, 8u, 9u, 11u}) {
		view.groups[g] = true;
	}
	const render::Picture top = apps::phraseTop(*art, view), bottom = apps::phraseBottom(*art);
	if (const char *folder = std::getenv("PT_PHRASE_PICTURES")) {
		write(folder, "open.top", top);
		write(folder, "open.bottom", bottom);
	}
}

}  // namespace

int main() {
	playersRom();
	return test::finish("phrase_screen_test");
}
