// The field's menus (docs/design/field-menus.md) on synthetic art: the window's frame and fill, the YES/NO menu's words
// and cursor, and the signboard's frame, picture, window and letters; with PT_ROM, the art read from the player's ROM.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "field_menu.h"
#include "assets/battle_art.h"
#include "sim/bag.h"
#include "sim/eggs.h"
#include "rom_fixture.h"


using namespace pt;
using test::failures;

namespace pt::field_menu_test {

void window() {
	const apps::MenuArt a = art();
	const render::Picture p = apps::menuWindow(a, 6, 4);
	PT_CHECK(p.extent.width == 64 && p.extent.height == 48);
	PT_CHECK(at(p, 0, 0) == rgba(1000) && at(p, 8, 0) == rgba(2000) && at(p, 55, 0) == rgba(2000) && at(p, 63, 0) == rgba(3000));
	PT_CHECK(at(p, 0, 8) == rgba(4000) && at(p, 63, 39) == rgba(6000));
	PT_CHECK(at(p, 0, 47) == rgba(7000) && at(p, 30, 47) == rgba(8000) && at(p, 63, 47) == rgba(9000));
	PT_CHECK(at(p, 8, 8) == rgba(30001) && at(p, 55, 39) == rgba(30001));
	apps::MenuArt clear = a;
	clear.frame.data.assign(9 * 32, 0);
	PT_CHECK(at(apps::menuWindow(clear, 6, 4), 0, 0)[3] == 0);  // colour 0 of the frame is clear
}

void yesNo() {
	const apps::MenuArt a = art();
	const formats::Font f = font();
	const render::Picture yes = apps::yesNoPicture(a, f, {5, 6}, {7}, 0);
	// Words from the window's (8, 0) and (8, 16), the cursor at (0, 0): the window's top left is (8, 8).
	PT_CHECK(at(yes, 16, 8) == rgba(2001) && at(yes, 24, 8) == rgba(2001) && at(yes, 16, 24) == rgba(2001));
	PT_CHECK(at(yes, 8, 8) == rgba(2001) && at(yes, 8, 24) == rgba(30001));
	const render::Picture no = apps::yesNoPicture(a, f, {5, 6}, {7}, 1);
	PT_CHECK(at(no, 8, 8) == rgba(30001) && at(no, 8, 24) == rgba(2001));
	// A window 5 tiles wide: the frame's right column at 48.
	const render::Picture narrow = apps::yesNoPicture(a, f, {5, 6}, {7}, 0, 5);
	PT_CHECK(narrow.extent.width == 56 && narrow.extent.height == 48 && at(narrow, 48, 20) == rgba(6000));
}

// A script's menu (field-menus.md, Script menus) with the test font, 8 wide a letter.
void scriptMenu() {
	const apps::MenuArt a = art();
	const formats::Font f = font();
	using Texts = std::vector<std::vector<std::uint16_t>>;
	// Widest 24: a column of ceil((24 + 12) / 8) = 5 tiles, 3 options of 2 tiles each; the cursor at the window's
	// (0, 0), the letters at (11, 16 x row).
	const render::Picture three = apps::scriptMenuPicture(a, f, Texts{{5, 6, 7}, {5}, {5, 6}}, {.cursor = 1});
	PT_CHECK(three.extent.width == 56 && three.extent.height == 64);
	PT_CHECK(at(three, 8 + 11, 8) == rgba(2001) && at(three, 8 + 11, 8 + 32) == rgba(2001) && at(three, 8, 8)[3] != 0 &&
			 at(three, 8, 8) == rgba(30001) && at(three, 8, 24) == rgba(2001));
	// A list: the cursor at (2, 1), the letters at (12, 1).
	const render::Picture list = apps::scriptMenuPicture(a, f, Texts{{5}, {5}}, {.cursor = 0, .list = true});
	PT_CHECK(at(list, 8 + 2, 9) == rgba(2001) && at(list, 8 + 12, 9) == rgba(2001) && at(list, 8 + 11, 8) == rgba(30001));
	// Two columns: 2 x 5 tiles, the second's letters 24 + 22 pixels on; letters past the window are cut.
	const render::Picture columns = apps::scriptMenuPicture(a, f, Texts{{5, 6, 7}, {5}, {5}, {5}}, {.columns = 2});
	PT_CHECK(columns.extent.width == 8 * 12 && columns.extent.height == 48);
	PT_CHECK(at(columns, 8 + 46 + 11, 8) == rgba(2001) && at(columns, 8 + 46 + 11, 24) == rgba(2001));
	// A list of 10 shows 8 rows from its top; the top moves only when the cursor leaves them.
	const render::Picture scrolled = apps::scriptMenuPicture(a, f, Texts(10, {5}), {.cursor = 9, .list = true, .top = 2});
	PT_CHECK(scrolled.extent.height == 8 * 18 && at(scrolled, 8 + 2, 9 + 7 * 16) == rgba(2001));
	PT_CHECK(apps::listTop(0, 7, 10) == 0 && apps::listTop(0, 8, 10) == 1 && apps::listTop(2, 6, 10) == 2 &&
			 apps::listTop(2, 1, 10) == 1);
	// 742's list keeps the cursor 3 rows in (tools/harness/menu_tutor.py): down to row 9 of 18 the top is 5, back up
	// to 6 it is 3, and the ends stop it.
	PT_CHECK(apps::listTop(0, 4, 18, apps::kTutorListMargin) == 0 && apps::listTop(4, 9, 18, apps::kTutorListMargin) == 5 &&
			 apps::listTop(5, 6, 18, apps::kTutorListMargin) == 3 && apps::listTop(10, 17, 18, apps::kTutorListMargin) == 10 &&
			 apps::listTop(3, 2, 18, apps::kTutorListMargin) == 0);
	// Placed at tile (20, 12), or by its right and bottom edges there.
	PT_CHECK((apps::scriptMenuAt(20, 12, false, false, {56, 64}) == std::array<std::int32_t, 2>{152, 88}));
	PT_CHECK((apps::scriptMenuAt(20, 12, true, true, {56, 64}) == std::array<std::int32_t, 2>{152 - 40, 88 - 48}));
}

// Board frame tile t is all colour t % 15 + 1, picture tiles all 14; style s's colour n is s x 100 + n.
void board() {
	apps::BoardArt b;
	b.frame.bits = 4;
	for (std::uint8_t t = 0; t < 18; ++t) {
		const auto v = static_cast<std::uint8_t>(t % 15 + 1);
		b.frame.data.insert(b.frame.data.end(), 32, static_cast<std::uint8_t>(v | v << 4));
	}
	for (std::uint16_t style = 0; style < 3; ++style) {
		for (std::uint16_t n = 0; n < 16; ++n) {
			b.colors.push_back(static_cast<std::uint16_t>(style * 100 + n));
		}
	}
	formats::g2d::Tiles picture;
	picture.bits = 4;
	picture.data.assign(24 * 32, 0xEE);
	apps::MessageArt textArt;
	textArt.windowColors[1] = 0x7FFF;
	render::Picture text{apps::kMessageBox, std::vector<std::uint8_t>(std::size_t{256} * 48 * 4, 0)};
	const auto ink = rgba(0x7FFF);
	std::copy(ink.begin(), ink.end(), text.rgba.begin() + (8 * 256 + 16) * 4);  // the window's first pixel
	const render::Picture zero = apps::boardPicture(b, &picture, 0, text, textArt);
	PT_CHECK(zero.extent.width == 256 && zero.extent.height == 48);
	PT_CHECK(at(zero, 0, 0) == rgba(1) && at(zero, 8, 0) == rgba(2) && at(zero, 100, 0) == rgba(3) && at(zero, 232, 0) == rgba(4) &&
			 at(zero, 255, 0) == rgba(6));
	PT_CHECK(at(zero, 0, 8) == rgba(7) && at(zero, 8, 8) == rgba(8) && at(zero, 232, 8) == rgba(10) && at(zero, 0, 40) == rgba(13) &&
			 at(zero, 255, 47) == rgba(3));  // tile 17 is colour 17 % 15 + 1
	PT_CHECK(at(zero, 16, 8) == rgba(14) && at(zero, 63, 39) == rgba(14) && at(zero, 64, 8) == rgba(9));
	PT_CHECK(at(zero, 72, 8) == rgba(1) && at(zero, 80, 8) == rgba(15));  // the letter moved to the window at tile 9
	const render::Picture two = apps::boardPicture(b, nullptr, 2, text, textArt);
	PT_CHECK(at(two, 16, 8) == rgba(201) && at(two, 64, 8) == rgba(215) && at(two, 100, 0) == rgba(203));
}

// A fade's level frame by frame, as the game's master brightness read in tools/harness/menu_fade.py.
void fades() {
	const auto levels = [](bool in, std::uint16_t steps, std::uint16_t stepFrames, std::uint32_t frames) {
		std::vector<int> out;
		for (std::uint32_t f = 0; f < frames; ++f) {
			out.push_back(apps::fadeLevel(script::Fade{.in = in, .steps = steps, .stepFrames = stepFrames, .elapsed = f}));
		}
		return out;
	};
	PT_CHECK(levels(false, 6, 1, 14) == (std::vector<int>{0, 2, 2, 5, 5, 7, 7, 10, 10, 13, 13, 16, 16, 16}));
	PT_CHECK(levels(true, 6, 1, 14) == (std::vector<int>{16, 13, 13, 10, 10, 8, 8, 5, 5, 2, 2, 0, 0, 0}));
	PT_CHECK(levels(false, 4, 1, 9) == (std::vector<int>{0, 4, 4, 8, 8, 12, 12, 16, 16}));
	PT_CHECK(levels(true, 4, 1, 9) == (std::vector<int>{16, 12, 12, 8, 8, 4, 4, 0, 0}));
	PT_CHECK(levels(false, 7, 1, 15) == (std::vector<int>{0, 2, 2, 4, 4, 6, 6, 9, 9, 11, 11, 13, 13, 16, 16}));
	PT_CHECK(levels(true, 7, 1, 15) == (std::vector<int>{16, 13, 13, 11, 11, 9, 9, 6, 6, 4, 4, 2, 2, 0, 0}));
	PT_CHECK(levels(false, 5, 2, 8) == (std::vector<int>{0, 0, 0, 3, 3, 3, 3, 6}));
	PT_CHECK(levels(true, 5, 2, 21) == (std::vector<int>{16, 16, 16, 12, 12, 12, 12, 9, 9, 9, 9, 6, 6, 6, 6, 3, 3, 3, 3, 0, 0}));
	PT_CHECK(levels(false, 3, 3, 18) ==
			 (std::vector<int>{0, 0, 0, 0, 0, 5, 5, 5, 5, 5, 5, 10, 10, 10, 10, 10, 10, 16}));
	PT_CHECK(levels(true, 3, 3, 18) == (std::vector<int>{16, 16, 16, 16, 16, 10, 10, 10, 10, 10, 10, 5, 5, 5, 5, 5, 5, 0}));
	PT_CHECK(levels(false, 1, 2, 5) == (std::vector<int>{0, 0, 0, 16, 16}));
	PT_CHECK(levels(true, 1, 2, 5) == (std::vector<int>{16, 16, 16, 0, 0}));
	const render::Picture half = apps::fadePicture(true, 8);
	PT_CHECK(half.extent.width == 8 && half.rgba[0] == 255 && half.rgba[3] == 128);
	PT_CHECK(apps::fadePicture(false, 16).rgba[0] == 0 && apps::fadePicture(false, 16).rgba[3] == 255);
}

// The icon's frame by HP, as tools/harness/menu_party.py's runs show it: 8, 12, 24 and 40 frames a frame, the first
// 2 short; a fainted member's held.
void iconFrames() {
	const auto frames = [](std::uint16_t hp, std::uint32_t count) {
		std::vector<int> out;
		for (std::uint32_t f = 0; f < count; ++f) {
			out.push_back(apps::partyIconFrame(apps::PartyMemberShown{{}, std::nullopt, 6, hp, 23, 387}, f));
		}
		return out;
	};
	const auto changes = [](const std::vector<int> &v) {
		std::vector<std::size_t> at;
		for (std::size_t i = 1; i < v.size(); ++i) {
			if (v[i] != v[i - 1]) {
				at.push_back(i);
			}
		}
		return at;
	};
	PT_CHECK(changes(frames(23, 40)) == (std::vector<std::size_t>{6, 14, 22, 30, 38}));
	PT_CHECK(changes(frames(22, 40)) == (std::vector<std::size_t>{10, 22, 34}));
	PT_CHECK(changes(frames(12, 40)) == (std::vector<std::size_t>{10, 22, 34}));
	PT_CHECK(changes(frames(11, 80)) == (std::vector<std::size_t>{22, 46, 70}));
	PT_CHECK(changes(frames(5, 80)) == (std::vector<std::size_t>{22, 46, 70}));
	PT_CHECK(changes(frames(4, 120)) == (std::vector<std::size_t>{38, 78, 118}));
	PT_CHECK(changes(frames(1, 120)) == (std::vector<std::size_t>{38, 78, 118}));
	PT_CHECK(changes(frames(0, 120)).empty());
}

// The field menu's entries and keys.
void fieldMenu() {
	using apps::FieldEntry;
	using input::Action;
	PT_CHECK(apps::fieldEntries(false) == (std::vector<FieldEntry>{FieldEntry::Bag, FieldEntry::Player, FieldEntry::Save,
																	FieldEntry::Options, FieldEntry::Exit}));
	apps::FieldMenu m{apps::fieldEntries(true)};
	PT_CHECK(m.entries.size() == 6 && m.entries[0] == FieldEntry::Pokemon);
	PT_CHECK(!apps::stepFieldMenu(m, press(Action::Up)) && m.cursor == 5);  // round to Exit
	PT_CHECK(!apps::stepFieldMenu(m, press(Action::Down)) && m.cursor == 0);
	(void)apps::stepFieldMenu(m, press(Action::Down));
	m.notice = true;
	PT_CHECK(apps::stepFieldMenu(m, press(Action::Confirm)) == FieldEntry::Bag && !m.notice && !m.closed);
	m.cursor = 5;
	PT_CHECK(!apps::stepFieldMenu(m, press(Action::Confirm)) && m.closed);
	for (const Action close : {Action::Cancel, Action::Menu}) {
		apps::FieldMenu n{apps::fieldEntries(true)};
		PT_CHECK(!apps::stepFieldMenu(n, press(close)) && n.closed);
	}
	// The window: 11 x 18 tiles for six rows; the words from the window's (28, 4), a row each 24 pixels.
	const render::Picture p = apps::fieldMenuPicture(art(), font(), std::vector<std::vector<std::uint16_t>>(6, {5}), 1);
	PT_CHECK(p.extent.width == 104 && p.extent.height == 160);
	PT_CHECK(at(p, 8 + 28, 8 + 4 + 24 * 5) == rgba(2001) && at(p, 8 + 12, 8 + 4 + 24) == rgba(2001) &&
			 at(p, 8 + 12, 8 + 4) == rgba(30001));
	// With sprites: no arrow; each row's icon from (6, 4 + 24 row), its block's colour 1 in row 0, the chosen one's in
	// row 1, a quarter turn about its centre taking its pixel (1, 1) to (31, 1); the highlight's three blocks from
	// (4, 4 + 24 cursor).
	apps::FieldMenuSprites sprites;
	constexpr std::size_t kBlockTiles = 16, kIconBlocks = 7, kTileBytes = 32;
	sprites.icons.data.assign(kIconBlocks * kBlockTiles * kTileBytes, 0);
	sprites.highlight.data.assign(3 * kBlockTiles * kTileBytes, 0);
	for (std::size_t b = 0; b < kIconBlocks; ++b) {
		sprites.icons.data[b * kBlockTiles * kTileBytes + 4] = 0x10;  // pixel (1, 1) of each icon
	}
	sprites.highlight.data[2 * kBlockTiles * kTileBytes] = 0x01;  // the left block's pixel (0, 0)
	sprites.colors.colors.assign(32, 0);
	sprites.colors.colors[1] = 1111;
	sprites.colors.colors[17] = 2222;
	const std::vector<FieldEntry> entries = apps::fieldEntries(true);
	const auto drawn = [&](apps::FieldMenuPose pose) {
		return apps::fieldMenuPicture(art(), font(), std::vector<std::vector<std::uint16_t>>(6, {5}), 1, &sprites, entries,
									  pose);
	};
	const render::Picture still = drawn({});
	PT_CHECK(at(still, 8 + 12, 8 + 4 + 24) != rgba(2001) && at(still, 7, 5) == rgba(1111));
	PT_CHECK(at(still, 7, 5 + 24) == rgba(2222) && at(still, 4, 4 + 24) == rgba(2222));
	constexpr std::uint16_t kQuarter = 0x4000;
	const render::Picture turned = drawn({kQuarter, 4096});
	PT_CHECK(at(turned, 7, 5 + 24) != rgba(2222) && at(turned, 6 + 31, 5 + 24) == rgba(2222));
	// Its pose: grown by the second animation of the entry's three, from 2 frames a tick, then the third, looping.
	apps::FieldMenuSprites moving;
	formats::g2d::Sequence grow{0, 1, 1, {{{0, 0, 5000, 5000, 0, 0}, 2}}};
	formats::g2d::Sequence rock{0, 1, 2, {{{0, 100, 4096, 4096, 0, 0}, 1}, {{0, 200, 4096, 4096, 0, 0}, 1}}};
	moving.moves.sequences = {{}, {}, {}, {}, grow, rock};
	PT_CHECK(apps::fieldMenuPose(moving, FieldEntry::Pokemon, true, 3) == (apps::FieldMenuPose{0, 5000}));
	PT_CHECK(apps::fieldMenuPose(moving, FieldEntry::Pokemon, true, 4) == (apps::FieldMenuPose{100, 4096}));
	PT_CHECK(apps::fieldMenuPose(moving, FieldEntry::Pokemon, true, 6) == (apps::FieldMenuPose{200, 4096}));
	PT_CHECK(apps::fieldMenuPose(moving, FieldEntry::Pokemon, false, 4) == (apps::FieldMenuPose{100, 4096}));
	PT_CHECK(apps::fieldMenuPose(moving, FieldEntry::Bag, false, 4) == apps::FieldMenuPose{});
	// The girl's Bag is block 9, its animations from 27; her other entries are the boy's.
	static_assert(apps::fieldMenuBlock(FieldEntry::Bag, true) == apps::kMenuGirlBagBlock &&
				  apps::fieldMenuBlock(FieldEntry::Bag, false) == 2 && apps::fieldMenuBlock(FieldEntry::Save, true) == 4);
	PT_CHECK(apps::fieldMenuPose(moving, FieldEntry::Bag, false, 4, true) == apps::FieldMenuPose{});
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("field_menu_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	auto a = apps::readMenuArt(fs::Tree(*image));
	PT_CHECK(a && a->frame.count() >= 9);
	auto b = apps::readBoardArt(fs::Tree(*image));
	PT_CHECK(b && b->frame.count() >= 18 && b->colors.size() >= 48);
	PT_CHECK(apps::readBoardPicture(fs::Tree(*image), 0, 0).has_value() && !apps::readBoardPicture(fs::Tree(*image), 2, 0));
	drawnInPlay(*image);
	partyUses(*image);
	switchInPlay(*image);
	memberItems(*image);
	flyByMap(*image);
	townMapView(*image);
	bagPick(*image);
	groupName(*image);
	geonet(*image);
	scratchCards(*image);
	contestRecord(*image);
	legendScene(*image);
	hatchInPlay(*image, false);
	hatchInPlay(*image, true);
	contestInPlay(*image);
	fameInPlay(*image);
	dexInPlay(*image);
	cardInPlay(*image);
	optionsInPlay(*image);
	partyPickInPlay(*image);
	contestPickInPlay(*image);
	teamPickInPlay(*image);
	dayCarePickInPlay(*image);
	namingInPlay(*image);
	itemMenuInPlay(*image);
	giveTiming(fs::Tree(*image));
	medicineTiming(fs::Tree(*image));
	medicineInPlay(*image);
	giveInPlay(*image);
	teachInPlay(*image);
	teachByMouse(*image);
	forgetInPlay(*image);
	trashInPlay(*image);
	repelInPlay(*image);
}

}  // namespace pt::field_menu_test

int main() {
	using namespace field_menu_test;
	window();
	yesNo();
	scriptMenu();
	fieldMenu();
	fades();
	iconFrames();
	board();
	overlaysInOrder();
	memberRows();
	playersRom();
	return test::finish("field_menu_test");
}
