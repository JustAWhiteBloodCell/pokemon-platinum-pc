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
	apps::stepDexScreen(s, press(input::Action::Confirm));
	PT_CHECK(!s.entry);  // a number not seen has no page
	apps::stepDexScreen(s, press(input::Action::Down));
	apps::stepDexScreen(s, press(input::Action::Confirm));
	PT_CHECK(s.entry && s.cursor == 2);
	apps::stepDexScreen(s, press(input::Action::Up));
	PT_CHECK(s.entry && s.cursor == 2);
	apps::stepDexScreen(s, press(input::Action::Cancel));
	PT_CHECK(!s.entry && !s.closed);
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

	// The entry page: Turtwig caught and seen only; refused for no species and for type 9.
	auto page = apps::readDexEntryArt(tree);
	auto banks = sim::dex::entryText(formats::dex::Record(), 2);
	PT_CHECK(page.has_value() && banks.has_value());
	if (!page || !banks) {
		return;
	}
	const std::array<std::uint8_t, 2> grass{12, 12};
	auto caughtPage = apps::readDexEntry(tree, *art, 387, 1, true, false, grass, *banks);
	auto seenPage = apps::readDexEntry(tree, *art, 387, 1, false, false, grass, *banks);
	PT_CHECK(caughtPage.has_value() && seenPage.has_value());
	PT_CHECK(!apps::readDexEntry(tree, *art, 0, 1, true, false, grass, *banks));
	PT_CHECK(!apps::readDexEntry(tree, *art, 387, 1, true, false, {9, 9}, *banks));
	if (!caughtPage || !seenPage) {
		return;
	}
	const render::Picture shown = apps::dexEntryPicture(*art, *page, *caughtPage);
	opaque = shown.extent.width == 256 && shown.extent.height == 192;
	for (std::size_t i = 3; i < shown.rgba.size(); i += 4) {
		opaque = opaque && shown.rgba[i] == 255;
	}
	PT_CHECK(opaque && apps::dexEntryPicture(*art, *page, *seenPage).rgba != shown.rgba);

	// The Pokémon's picture: a sheet's opaque pixel lands at the sheet's place plus its own; clear ones show nothing.
	formats::Image sheet{80, 80, std::vector<std::uint8_t>(80 * 80 * 4, 0)};
	const std::size_t dot = (std::size_t{50} * 80 + 30) * 4;
	sheet.rgba[dot] = 255, sheet.rgba[dot + 3] = 255;
	const auto red = [](const render::Picture &p, std::int32_t x, std::int32_t y) {
		const std::size_t i = (static_cast<std::size_t>(y) * 256 + static_cast<std::size_t>(x)) * 4;
		return p.rgba[i] == 255 && p.rgba[i + 1] == 0 && p.rgba[i + 2] == 0;
	};
	s->cursor = 0;  // a species, so no mark in the box
	const render::Picture list = apps::dexListPicture(*art, *s, &sheet), entryShown = apps::dexEntryPicture(*art, *page, *caughtPage, &sheet);
	PT_CHECK(red(list, apps::kDexPictureX + 30, apps::kDexPictureY + 50));
	PT_CHECK(red(entryShown, apps::kDexPictureX + apps::kDexEntryShift + 30, apps::kDexPictureY + apps::kDexEntryShift + 50));
	std::size_t changed = 0;
	const render::Picture bare = apps::dexListPicture(*art, *s);
	for (std::size_t i = 0; i < bare.rgba.size(); ++i) {
		changed += bare.rgba[i] != list.rgba[i];
	}
	PT_CHECK(changed <= 3);
}

}  // namespace

int main() {
	cursor();
	numbers();
	playersRom();
	return test::finish("dex_screen_test");
}
