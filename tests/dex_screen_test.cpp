// The Pokédex's list page (docs/design/pokedex-screen.md): the cursor's moves and the row numbers on a synthetic
// listing; with PT_ROM, its art and picture. tools/harness/dexscreen_picture.py compares the picture with the game's.

#include <algorithm>
#include <array>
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
	PT_CHECK(s.entry && s.cursor == 2 && !s.area);
	apps::stepDexScreen(s, press(input::Action::Right));
	PT_CHECK(s.entry && s.area);
	apps::stepDexScreen(s, press(input::Action::Right));
	PT_CHECK(s.entry && s.area && s.cry && !s.size);  // the cry page
	apps::stepDexScreen(s, press(input::Action::Left));
	PT_CHECK(s.area && !s.cry);
	apps::stepDexScreen(s, press(input::Action::Right));
	apps::stepDexScreen(s, press(input::Action::Right));
	PT_CHECK(s.entry && s.area && s.cry && s.size);  // the size page
	apps::stepDexScreen(s, press(input::Action::Right));
	PT_CHECK(s.size && s.weight && s.weightFrames == 0);  // its weight check
	apps::stepDexScreen(s, press(input::Action::Right));
	PT_CHECK(s.weight && !s.forms && s.weightFrames == 1);  // the forms page not given
	s.formsGiven = true;
	apps::stepDexScreen(s, press(input::Action::Right));
	PT_CHECK(s.weight && s.forms && s.form == 0);  // the forms page
	apps::stepDexScreen(s, press(input::Action::Right));
	apps::stepDexScreen(s, press(input::Action::Confirm));
	PT_CHECK(s.forms && s.form == 2);  // the next form, twice
	apps::stepDexScreen(s, press(input::Action::Left));
	PT_CHECK(s.weight && !s.forms);
	apps::stepDexScreen(s, press(input::Action::Left));
	PT_CHECK(s.size && !s.weight);
	apps::stepDexScreen(s, press(input::Action::Left));
	PT_CHECK(s.entry && s.area && s.cry && !s.size);
	apps::stepDexScreen(s, press(input::Action::Left));
	apps::stepDexScreen(s, press(input::Action::Left));
	PT_CHECK(s.entry && !s.area);
	for (int i = 0; i < 4; ++i) {
		apps::stepDexScreen(s, press(input::Action::Right));
	}
	apps::stepDexScreen(s, press(input::Action::Cancel));
	PT_CHECK(!s.entry && !s.area && !s.cry && !s.size && !s.weight && !s.forms && !s.closed);
	apps::stepDexScreen(s, press(input::Action::Confirm));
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
// The size page's values (pokedex-screen.md, The size page): members 6, 5, 10 and 9 by species for a boy, 4, 3, 8
// and 7 for a girl; refused for no species and for a scale of 0.
void sizes() {
	formats::dex::Lists lists;
	for (std::size_t k = 0; k < lists.sizes.size(); ++k) {
		lists.sizes[k].assign(formats::dex::speciesCount + 1, static_cast<std::uint16_t>(256 + k));
	}
	lists.sizes[7][387] = 28;
	lists.sizes[6][387] = 0xFFFB;  // -5
	auto shown = apps::dexSize(lists, 387, {}, {}, false);
	PT_CHECK(shown && shown->scale == 259 && shown->trainerScale == 258 && shown->y == 28 && shown->trainerY == -5);
	auto girl = apps::dexSize(lists, 387, {}, {}, true);
	PT_CHECK(girl && girl->scale == 257 && girl->trainerScale == 256 && girl->y == 261 && girl->trainerY == 260);
	PT_CHECK(!apps::dexSize(lists, 0, {}, {}, false) && !apps::dexSize(lists, 494, {}, {}, false));
	lists.sizes[3][387] = 0;
	PT_CHECK(!apps::dexSize(lists, 387, {}, {}, false) && apps::dexSize(lists, 387, {}, {}, true));
}

// The weight check's seesaw (pokedex-screen.md, The weight check), from balance rows like the ROM's: a tilt alone
// starts 6 steps (12 frames) in; a wobble first swings toward the lighter side's rise for 33 steps; a hop lifts the
// lighter side's icon by speed * t + t * t / 2, then shakes it 2 pixels right and left. Refused: no species.
void balances() {
	apps::DexWeightArt art;
	art.rows = {{0, true, 128, 0, false, 0},
				{10, true, 128, 728, false, 0},
				{300, false, 256, 2730, false, 0},
				{1550, false, 768, 2730, true, -2}};
	apps::DexWeight shown{387, 101, 380, {}, {}, false};
	const auto angle = [&](std::uint32_t frames) { return apps::dexBalanceAt(art, shown, frames).angle; };
	PT_CHECK(angle(11) == 0 && angle(12) == 256 && angle(30) == 2560 && angle(32) == 2730 && angle(400) == 2730);
	shown.weight = 375;  // 5 lighter: a wobble, then 728
	PT_CHECK(angle(12) == 0 && angle(14) == 182 && angle(18) == 546 && angle(20) == 546 && angle(28) == -182);
	PT_CHECK(angle(76) == 0 && angle(78) == 128 && angle(400) == 728);
	shown.weight = 380;  // level: the wobble starts down on the Pokémon's side
	PT_CHECK(angle(14) == -182 && angle(400) == 0);
	shown.weight = 1500;  // 1120 heavier: the player's side rises, and the player's icon hops
	const auto at = [&](std::uint32_t step) { return apps::dexBalanceAt(art, shown, 2 * step); };
	PT_CHECK(at(9).angle == -2730 && at(10).hopY == 0 && at(11).hopY == -2 && at(11).trainerHops);
	PT_CHECK(at(12).hopY == -2 && at(14).hopY == 0 && at(14).shakeX == 0);
	PT_CHECK(at(15).shakeX == 2 && at(16).shakeX == 2 && at(17).shakeX == -2 && at(19).shakeX == 0 && at(19).hopY == 0);
	shown.weight = 100000;  // past every row: level
	PT_CHECK(apps::dexBalanceAt(art, shown, 400) == apps::DexBalance{});
	formats::dex::Lists lists;
	lists.weight.assign(formats::dex::speciesCount + 1, 7);
	auto girl = apps::dexWeight(lists, 387, {}, {}, true);
	PT_CHECK(girl && girl->weight == 7 && girl->trainerWeight == 340);
	PT_CHECK(!apps::dexWeight(lists, 0, {}, {}, false) && !apps::dexWeight(lists, 494, {}, {}, false));
}

// The size page from the ROM: at scale 256 a picture's pixel lands at its place, the Pokémon's at (88, 89) less 40 a
// side and its colour a sixteenth, the trainer's at (167, 80) less 40 and black; at 512 a 2 x 2 block shows as 1.
void sizePage(const fs::Tree &tree, const apps::DexArt &art, const apps::DexEntryArt &page) {
	auto size = apps::readDexSizeArt(tree);
	PT_CHECK(size.has_value());
	if (!size) {
		return;
	}
	formats::Image sheet{80, 80, std::vector<std::uint8_t>(80 * 80 * 4, 0)};
	const std::size_t dot = (std::size_t{50} * 80 + 30) * 4;
	sheet.rgba[dot] = 255, sheet.rgba[dot + 3] = 255;
	const auto at = [](const render::Picture &p, std::int32_t x, std::int32_t y) {
		const std::size_t i = (static_cast<std::size_t>(y) * 256 + static_cast<std::size_t>(x)) * 4;
		return std::array<std::uint8_t, 3>{p.rgba[i], p.rgba[i + 1], p.rgba[i + 2]};
	};
	apps::DexSize shown;
	shown.species = 387;
	shown.scale = shown.trainerScale = 256;
	const render::Picture bare = apps::dexSizePicture(art, page, *size, shown, nullptr, nullptr);
	const render::Picture both = apps::dexSizePicture(art, page, *size, shown, &sheet, &sheet);
	PT_CHECK((at(both, 78, 99) == std::array<std::uint8_t, 3>{8, 0, 0}));
	PT_CHECK((at(both, 157, 90) == std::array<std::uint8_t, 3>{0, 0, 0}));
	std::size_t changed = 0;
	for (std::size_t i = 0; i < bare.rgba.size(); i += 4) {
		changed += bare.rgba[i] != both.rgba[i] || bare.rgba[i + 1] != both.rgba[i + 1];
	}
	PT_CHECK(changed == 2);
	shown.y = 10;
	shown.scale = 128;  // twice the size: 2 x 2 pixels, 10 lower
	const render::Picture big = apps::dexSizePicture(art, page, *size, shown, &sheet, nullptr);
	std::size_t dark = 0;
	for (std::int32_t y = 60; y < 140; ++y) {
		for (std::int32_t x = 40; x < 140; ++x) {
			dark += at(big, x, y) == std::array<std::uint8_t, 3>{8, 0, 0};
		}
	}
	PT_CHECK(dark == 4 && at(big, 68, 119) == (std::array<std::uint8_t, 3>{8, 0, 0}));
}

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

	sizePage(tree, *art, *page);
	// The cry page at rest: the band's line across row 151 in the page's colour 9:6, and the picture at (8, 25).
	auto cry = apps::readDexCryArt(tree);
	PT_CHECK(cry.has_value());
	if (cry) {
		formats::Image corner{80, 80, std::vector<std::uint8_t>(80 * 80 * 4, 0)};
		corner.rgba[0] = corner.rgba[3] = 255;
		const render::Picture cryShown = apps::dexCryPicture(*art, *page, *cry, &corner);
		const auto at = [&](std::size_t x, std::size_t y) { return std::span(cryShown.rgba).subspan((y * 256 + x) * 4, 3); };
		PT_CHECK(at(8, 25)[0] == 255 && at(8, 25)[1] == 0 && at(0, 151)[0] == at(255, 151)[0] &&
				 at(0, 151)[1] != at(0, 150)[1]);
	}
	// The weight check's balances, overlay 21's table: the harness's tilts (pokedex-screen.md, The weight check).
	auto weight = apps::readDexWeightArt(tree);
	PT_CHECK(weight && weight->rows.size() == 17 && weight->rows[1].most == 10 && weight->rows[1].wobble &&
			 weight->rows[1].angle == 728 && weight->rows[9].most == 300 && weight->rows[9].step == 256 &&
			 weight->rows[13].hop && weight->rows[13].hopSpeed == -2 && weight->rows[16].angle == 2730);

	// The area page: Turtwig has no area, so the banner shows; Starly's routes light cells and their edges.
	auto area = apps::readDexAreaArt(tree, *page);
	PT_CHECK(area.has_value());
	if (!area) {
		return;
	}
	auto turtwig = apps::dexArea(*area, 387, 1, false), starly = apps::dexArea(*area, 396, 1, false);
	PT_CHECK(turtwig && turtwig->unknown && starly && !starly->unknown);
	PT_CHECK(!apps::dexArea(*area, 396, 3, false) && !apps::dexArea(*area, 0, 1, false));
	if (turtwig && starly) {
		PT_CHECK(starly->grids[0][26][3] == 1 && starly->grids[0][25][3] == 3);  // area 12's cell, the edge above it
		const render::Picture none = apps::dexAreaPicture(*art, *page, *area, *turtwig);
		apps::DexArea hidden = *starly;
		hidden.blend = 0;
		const render::Picture lit = apps::dexAreaPicture(*art, *page, *area, *starly), off = apps::dexAreaPicture(*art, *page, *area, hidden);
		PT_CHECK(lit.rgba != off.rgba && none.rgba != off.rgba);
	}
	// Markers: Golbat's day list drops area 10, and area 3's kind byte gives the tall cell; Feebas's sit 18 higher.
	auto golbat = apps::dexArea(*area, 42, 1, false), feebas = apps::dexArea(*area, 349, 1, false);
	PT_CHECK(golbat && golbat->markers.size() == 8 && (golbat->markers[0] == apps::DexMarker{152, 117, 0}));
	PT_CHECK(feebas && (feebas->markers == std::vector<apps::DexMarker>{{152, 99, 5}}));
	if (golbat) {
		apps::DexArea marked = *golbat;
		apps::blinkDexArea(marked, 66);
		const render::Picture withMarks = apps::dexAreaPicture(*art, *page, *area, marked);
		marked.marked = false;
		PT_CHECK(withMarks.rgba != apps::dexAreaPicture(*art, *page, *area, marked).rgba);
	}
}

// Areas from a synthetic file: one lit cell takes a ring of edge pieces; a place past the grid is refused.
void areas() {
	apps::DexAreaArt art;
	for (auto &group : art.lists) {
		group.assign(3, {});
	}
	art.lists[6][1] = {1};  // species 1's day routes: area 1
	art.places.assign(3 * 0x24, 0);
	const std::array<std::uint8_t, 5> one{5, 7, 1, 1, 1};  // area 1: the cell (5, 7), lit
	std::copy(one.begin(), one.end(), art.places.begin() + 0x24);
	auto shown = apps::dexArea(art, 1, 1, false);
	PT_CHECK(shown && !shown->unknown);
	if (shown) {
		const apps::DexAreaGrid &g = shown->grids[0];
		PT_CHECK(g[7][5] == 1 && g[6][5] == 3 && g[8][5] == 2 && g[7][4] == 5 && g[7][6] == 4);
		PT_CHECK(g[6][4] == 20 && g[6][6] == 19 && g[8][4] == 18 && g[8][6] == 17 && g[5][5] == 0);
		PT_CHECK(shown->grids[1] == apps::DexAreaGrid{});
	}
	PT_CHECK(apps::dexArea(art, 2, 1, false) && apps::dexArea(art, 2, 1, false)->unknown);
	art.places[0x24] = 29;  // x 29 with width 1 fits; 30 does not
	PT_CHECK(apps::dexArea(art, 1, 1, false).has_value());
	art.places[0x24] = 30;
	PT_CHECK(!apps::dexArea(art, 1, 1, false));
	art.places.resize(0x24 + 2);  // the record cut short
	PT_CHECK(!apps::dexArea(art, 1, 1, false));
}

// Markers from a synthetic file: the time's list first, then the third list's areas not in it, the kind byte choosing
// the tall cell; a marker place past the file is refused.
void markers() {
	apps::DexAreaArt art;
	for (auto &group : art.lists) {
		group.assign(3, {});
	}
	art.lists[1][1] = {2};     // species 1's day markers
	art.lists[3][1] = {2, 1};  // and its third list
	art.markerPlaces = {0, 0, 0, 0, 4, 6, 1, 0, 2, 3, 0, 0};
	auto shown = apps::dexArea(art, 1, 1, false);
	PT_CHECK(shown && !shown->unknown);
	if (shown) {
		PT_CHECK((shown->markers == std::vector<apps::DexMarker>{{102, 47, 2}, {112, 62, 1}}));
	}
	art.markerPlaces.resize(10);
	PT_CHECK(!apps::dexArea(art, 1, 1, false));
}

// The blink: EVA up and down by one every 2 frames over 64; the lit pieces show in even cycles but their last step,
// the markers in odd cycles but their first (pokedex-screen.md, The blink).
void blink() {
	apps::DexArea a;
	const auto at = [&](std::uint32_t frames) {
		apps::blinkDexArea(a, frames);
		return std::tuple{a.blend, a.lit, a.marked};
	};
	using T = std::tuple<std::uint8_t, bool, bool>;
	PT_CHECK(at(0) == T(0, true, false) && at(1) == T(0, true, false) && at(2) == T(1, true, false));
	PT_CHECK(at(32) == T(16, true, false) && at(34) == T(15, true, false) && at(60) == T(2, true, false));
	PT_CHECK(at(62) == T(1, false, false) && at(64) == T(0, false, false) && at(66) == T(1, false, true));
	PT_CHECK(at(126) == T(1, false, true) && at(128) == T(0, true, false));
}

// The area page's time by the hour: night 0-3 and 20-23, morning 4-9, day 10-19.
void times() {
	const std::array<std::uint8_t, 24> want{2, 2, 2, 2, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2};
	for (std::uint8_t h = 0; h < want.size(); ++h) {
		PT_CHECK(apps::dexAreaTime(h) == want[h]);
	}
	PT_CHECK(!apps::dexAreaTime(24));
}

}  // namespace

// The mouse: a click on a row brings it to the cursor, kept in the list; on the cursor's row it opens the entry; on
// the entry and area pages a click on the right half pages on, on the left half back. Without a click nothing changes.
// The forms page's list (pokedex-screen.md, The forms page): the form species' forms from the record in the order
// seen, else the genders seen, or the one gender a species has.
void forms() {
	formats::dex::Record r;
	const auto words = [&](std::uint16_t species, std::uint8_t ratio = 31) {
		std::vector<std::uint16_t> out;
		auto shown = apps::dexForms(r, species, ratio);
		for (const apps::DexForm &f : shown ? shown->forms : std::vector<apps::DexForm>{}) {
			out.push_back(f.word);
		}
		return out;
	};
	PT_CHECK(words(422).empty());  // Shellos, no form seen
	r.shellos = 0x02;              // the West first, then the East
	PT_CHECK(words(422) == std::vector<std::uint16_t>({15, 16}));
	r.shellos = 0x03;  // the East alone
	PT_CHECK(words(422) == std::vector<std::uint16_t>({16}));
	r.burmy = 0xFF ^ 0x3F ^ (2 | 0 << 2 | 1 << 4);  // the Trash Cloak, the Plant, the Sandy
	PT_CHECK(words(412) == std::vector<std::uint16_t>({19, 17, 18}));
	r.rotom = 0xFFFFFFF8 | 5u;  // the fifth form, then none
	PT_CHECK(words(479) == std::vector<std::uint16_t>({124}));
	r.caught.back() = 0xF1;  // Deoxys: the Attack form in its first slot
	PT_CHECK(words(386) == std::vector<std::uint16_t>({112}));
	r.unown.fill(0xFF);
	r.unown[0] = 7;
	r.unown[1] = 0;
	auto unown = apps::dexForms(r, 201, 0);
	PT_CHECK(unown && unown->forms.size() == 2 && unown->forms[0].form == 7 && unown->forms[1].word == 20);
	PT_CHECK(words(396) == std::vector<std::uint16_t>({13}));  // Starly: one gender, male
	sim::dex::mark(r.gender, 396);
	PT_CHECK(words(396) == std::vector<std::uint16_t>({14, 13}));  // female first, then male
	PT_CHECK(words(29, 0xFE) == std::vector<std::uint16_t>({14}) && words(32, 0) == std::vector<std::uint16_t>({13}));
	PT_CHECK(words(81, 0xFF) == std::vector<std::uint16_t>({21}));  // genderless
	PT_CHECK(!apps::dexForms(r, 0, 31) && !apps::dexForms(r, 494, 31));
}

void pointing() {
	using input::Action;
	const auto click = [](int x, int y, bool clicked = true) {
		return input::Pointer{std::array<float, 2>{(static_cast<float>(x) + 0.5f) / 256.0f,
												   (static_cast<float>(y) + 0.5f) / 192.0f},
							  true, clicked, clicked};
	};
	apps::DexScreen s = three();
	PT_CHECK(apps::pointedDex(s, {}, click(180, 106, false)) == input::Actions{} && s.cursor == 0);
	PT_CHECK(apps::pointedDex(s, {}, click(180, 106)) == input::Actions{} && s.cursor == 1);  // a row below
	PT_CHECK(apps::pointedDex(s, {}, click(180, 142)) == input::Actions{} && s.cursor == 2);  // four below: the last
	PT_CHECK(apps::pointedDex(s, {}, click(20, 26)) == input::Actions{} && s.cursor == 2);    // the picture's side
	PT_CHECK(apps::pointedDex(s, {}, click(180, 84)) == press(Action::Confirm));
	apps::stepDexScreen(s, press(Action::Confirm));
	PT_CHECK(s.entry && apps::pointedDex(s, {}, click(200, 10)) == press(Action::Right));
	PT_CHECK(apps::pointedDex(s, {}, click(10, 10)) == press(Action::Left));
	s.area = true;
	PT_CHECK(apps::pointedDex(s, {}, click(10, 10)) == press(Action::Left));
	PT_CHECK(apps::pointedDex(s, {}, click(128, 100)) == press(Action::Right));
	s.size = s.weight = true;
	PT_CHECK(apps::pointedDex(s, {}, click(10, 10)) == press(Action::Left));
	s.forms = true;
	PT_CHECK(apps::pointedDex(s, {}, click(200, 100)) == press(Action::Right));  // the next form
}

int main() {
	cursor();
	pointing();
	forms();
	numbers();
	areas();
	markers();
	blink();
	times();
	sizes();
	balances();
	playersRom();
	return test::finish("dex_screen_test");
}
