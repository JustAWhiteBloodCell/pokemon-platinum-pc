// The Pokédex's list page (docs/design/pokedex-screen.md): the cursor's moves and the row numbers on a synthetic
// listing; with PT_ROM, its art and picture. tools/harness/dexscreen_picture.py compares the picture with the game's.

#include <cstdio>
#include <cstdlib>

#include "apps/dex_screen.h"
#include "rom_fixture.h"

using namespace pt;

namespace {

input::Actions press(input::Action a) {
	input::Actions out;
	out.set(static_cast<std::size_t>(a));
	return out;
}

// Rows 1-3: species 1 caught, a gap, species 3 seen.
apps::DexScreen three() {
	apps::DexScreen s;
	s.national = true;
	s.listing.entries = {{1, true}, {3, false}};
	s.listing.rows = {std::uint16_t{0}, std::nullopt, std::uint16_t{1}};
	return s;
}

void cursor() {
	apps::DexScreen s = three();
	apps::stepDexScreen(s, press(input::Action::Up));
	PT_CHECK(s.cursor == 0 && !s.closed);
	for (int i = 0; i < 4; ++i) {
		apps::stepDexScreen(s, press(input::Action::Down));
	}
	PT_CHECK(s.cursor == 2);
	apps::stepDexScreen(s, press(input::Action::Up));
	PT_CHECK(s.cursor == 1);
	apps::stepDexScreen(s, press(input::Action::Cancel));
	PT_CHECK(s.closed);
}

void numbers() {
	apps::DexArt art;
	art.regional = {0, 7, 0, 9};
	apps::DexScreen s = three();
	PT_CHECK(apps::dexRowNumber(art, s, 0) == 1 && apps::dexRowNumber(art, s, 1) == 2 && apps::dexRowNumber(art, s, 2) == 3);
	s.national = false;
	PT_CHECK(apps::dexRowNumber(art, s, 0) == 7 && apps::dexRowNumber(art, s, 1) == 2 && apps::dexRowNumber(art, s, 2) == 9);
	PT_CHECK(apps::dexRowNumber(art, s, 9) == 10);
}

// With PT_ROM: the art reads; the picture is opaque and changes when the cursor moves.
void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("dex_screen_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	auto art = apps::readDexArt(tree);
	PT_CHECK(art.has_value());
	if (!art) {
		return;
	}
	sim::dex::Bits seen{}, caught{};
	for (const std::uint16_t species : {std::uint16_t{387}, std::uint16_t{390}, std::uint16_t{396}}) {
		sim::dex::mark(seen, species);
	}
	sim::dex::mark(caught, 387);
	auto s = apps::openDexScreen(*art, seen, caught, false);
	PT_CHECK(s.has_value() && s->listing.entries.size() == 3 && s->listing.caught() == 1);
	if (!s) {
		return;
	}
	const render::Picture first = apps::dexListPicture(*art, *s);
	bool opaque = first.extent.width == 256 && first.extent.height == 192;
	for (std::size_t i = 3; i < first.rgba.size(); i += 4) {
		opaque = opaque && first.rgba[i] == 255;
	}
	PT_CHECK(opaque);
	apps::stepDexScreen(*s, press(input::Action::Down));
	PT_CHECK(s->cursor == 1 && apps::dexListPicture(*art, *s).rgba != first.rgba);
}

}  // namespace

int main() {
	cursor();
	numbers();
	playersRom();
	return test::finish("dex_screen_test");
}
