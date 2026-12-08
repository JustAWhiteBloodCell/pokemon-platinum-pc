// The bag's screen (docs/design/pocket-screen.md): its list's rows and scroll, pockets and sounds, against the run the
// spec records (tools/harness/pockets_list.py): twelve items in the first pocket, Down to the end and Up to the top;
// the item menu's entries and steps (tools/harness/pockets_menu.py); with PT_ROM, its art and picture.

#include <cstdio>
#include <cstdlib>

#include "apps/pocket_screen.h"
#include "apps/pocket_screen_menu.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace {

input::Actions press(input::Action a) {
	input::Actions out;
	out.set(static_cast<std::size_t>(a));
	return out;
}

sim::bag::Bag twelve() {
	sim::bag::Bag bag;
	for (std::uint16_t i = 0; i < 12; ++i) {
		bag[0].push_back({static_cast<std::uint16_t>(17 + i), static_cast<std::uint16_t>(1 + 9 * i)});
	}
	return bag;
}

void list() {
	const sim::bag::Bag bag = twelve();
	apps::PocketScreen s = apps::openPocketScreen({}, bag);
	PT_CHECK(s.at.places[0] == (apps::PocketPlace{0, 1}));
	PT_CHECK(!apps::stepPocketScreen(s, bag, press(input::Action::Up)) && s.at.places[0] == (apps::PocketPlace{0, 1}) &&
			 s.sounds.empty());
	// Down 12 times: the row goes to 5, the list scrolls to 6, the row goes on to CLOSE BAG at 7; the sounds take turns.
	constexpr std::array<std::array<std::uint8_t, 2>, 12> downs{
		{{0, 2}, {0, 3}, {0, 4}, {0, 5}, {1, 5}, {2, 5}, {3, 5}, {4, 5}, {5, 5}, {6, 5}, {6, 6}, {6, 7}}};
	for (std::size_t i = 0; i < downs.size(); ++i) {
		PT_CHECK(!apps::stepPocketScreen(s, bag, press(input::Action::Down)));
		PT_CHECK(s.at.places[0] == (apps::PocketPlace{downs[i][0], downs[i][1]}));
		PT_CHECK(s.sounds == std::vector<std::uint16_t>{apps::kPocketCursorSounds[i % 3]});
	}
	PT_CHECK(!apps::stepPocketScreen(s, bag, press(input::Action::Down)) && s.sounds.empty());
	// Up 12 times: the row to 3, the list back to 0, the row to 1.
	constexpr std::array<std::array<std::uint8_t, 2>, 12> ups{
		{{6, 6}, {6, 5}, {6, 4}, {6, 3}, {5, 3}, {4, 3}, {3, 3}, {2, 3}, {1, 3}, {0, 3}, {0, 2}, {0, 1}}};
	for (const auto &[scroll, row] : ups) {
		PT_CHECK(!apps::stepPocketScreen(s, bag, press(input::Action::Up)) && s.at.places[0] == (apps::PocketPlace{scroll, row}));
	}
	PT_CHECK(!apps::stepPocketScreen(s, bag, press(input::Action::Up)) && s.sounds.empty());
	// Confirm chooses the item; on CLOSE BAG it closes.
	PT_CHECK(apps::stepPocketScreen(s, bag, press(input::Action::Confirm)) == std::uint16_t{17} && !s.closed &&
			 s.sounds == std::vector<std::uint16_t>{apps::kPocketChoiceSound});
	apps::PocketScreen empty = apps::openPocketScreen({}, sim::bag::Bag{});
	PT_CHECK(!apps::stepPocketScreen(empty, sim::bag::Bag{}, press(input::Action::Down)) &&
			 empty.at.places[0] == (apps::PocketPlace{0, 1}));
	PT_CHECK(!apps::stepPocketScreen(empty, sim::bag::Bag{}, press(input::Action::Confirm)) && empty.closed);
}

void pockets() {
	const sim::bag::Bag bag = twelve();
	apps::PocketScreen s = apps::openPocketScreen({}, bag);
	PT_CHECK(!apps::stepPocketScreen(s, bag, press(input::Action::Left)) && s.at.pocket == 7 &&
			 s.sounds == std::vector<std::uint16_t>{apps::kPocketSound});
	PT_CHECK(!apps::stepPocketScreen(s, bag, press(input::Action::Right)) && s.at.pocket == 0);
	PT_CHECK(!apps::stepPocketScreen(s, bag, press(input::Action::Right)) && s.at.pocket == 1);
	PT_CHECK(!apps::stepPocketScreen(s, bag, press(input::Action::Cancel)) && s.closed &&
			 s.sounds == std::vector<std::uint16_t>{apps::kPocketChoiceSound});
}

// The place kept between openings is fitted to the list now: a scroll of 2 and row 4 stay with twelve items; with
// two, the list cannot scroll and the cursor goes no further than CLOSE BAG.
void memory() {
	apps::PocketMemory kept;
	kept.places[0] = {2, 4};
	kept.pocket = 3;
	apps::PocketScreen s = apps::openPocketScreen(kept, twelve());
	PT_CHECK(s.at.places[0] == (apps::PocketPlace{2, 4}) && s.at.pocket == 3);
	sim::bag::Bag two;
	two[0] = {{17, 1}, {18, 2}};
	kept.places[0] = {6, 7};
	PT_CHECK(apps::openPocketScreen(kept, two).at.places[0] == (apps::PocketPlace{0, 3}));
	kept.places[0] = {0, 0};
	PT_CHECK(apps::openPocketScreen(kept, two).at.places[0] == (apps::PocketPlace{0, 1}));
}

// With PT_ROM: the art reads; the picture is opaque and the cursor's bar moves with the row; the icons of an item, of
// CLOSE BAG and of no such item. tools/harness/pockets_picture.py compares the picture with the game's.
void itemMenu() {
	using C = apps::ItemChoice;
	using formats::Pocket;
	formats::item::Item plain, used, kept, registrable;
	used.fieldUse = 1;
	kept.fieldUse = 1;
	kept.flags = apps::kItemNoGive;
	registrable.fieldUse = 1;
	registrable.flags = apps::kItemNoGive | apps::kItemRegistrable;
	PT_CHECK(apps::itemChoices(plain, Pocket::balls, 4, 0) == (std::vector{C::Give, C::Trash, C::Cancel}));
	PT_CHECK(apps::itemChoices(used, Pocket::items, 79, 0) == (std::vector{C::Use, C::Give, C::Trash, C::Cancel}));
	PT_CHECK(apps::itemChoices(used, Pocket::machines, 328, 0) == (std::vector{C::Use, C::Give, C::Cancel}));
	PT_CHECK(apps::itemChoices(kept, Pocket::machines, 420, 0) == (std::vector{C::Use, C::Cancel}));
	PT_CHECK(apps::itemChoices(used, Pocket::berries, 149, 0) ==
			 (std::vector{C::CheckTag, C::Use, C::Give, C::Trash, C::Cancel}));
	PT_CHECK(apps::itemChoices(used, Pocket::mail, 137, 0) == (std::vector{C::Check, C::Give, C::Trash, C::Cancel}));
	PT_CHECK(apps::itemChoices(registrable, Pocket::key, 450, 0) == (std::vector{C::Use, C::Register, C::Cancel}));
	PT_CHECK(apps::itemChoices(registrable, Pocket::key, 450, 450) == (std::vector{C::Use, C::Deselect, C::Cancel}));
	PT_CHECK(apps::itemChoices(registrable, Pocket::key, 449, 450) == (std::vector{C::Open, C::Register, C::Cancel}));
	PT_CHECK(apps::itemChoices(registrable, Pocket::key, 450, 0, true) == (std::vector{C::Walk, C::Register, C::Cancel}));

	apps::ItemMenu four{79, {C::Use, C::Give, C::Trash, C::Cancel}, 0, {}};
	PT_CHECK(!apps::stepItemMenu(four, press(input::Action::Up)) && four.cursor == 3 &&
			 four.sounds == std::vector<std::uint16_t>{apps::kPocketChoiceSound});
	PT_CHECK(!apps::stepItemMenu(four, press(input::Action::Down)) && four.cursor == 0);
	apps::ItemMenu menu{450, {C::Use, C::Register, C::Cancel}, 0, {}};
	PT_CHECK(!apps::stepItemMenu(menu, press(input::Action::Up)) && menu.cursor == 0 && menu.sounds.empty());
	PT_CHECK(!apps::stepItemMenu(menu, press(input::Action::Down)) && menu.cursor == 1 &&
			 menu.sounds == std::vector<std::uint16_t>{apps::kPocketChoiceSound});
	PT_CHECK(!apps::stepItemMenu(menu, press(input::Action::Down)) && menu.cursor == 2);
	PT_CHECK(!apps::stepItemMenu(menu, press(input::Action::Down)) && menu.cursor == 2 && menu.sounds.empty());
	PT_CHECK(!apps::stepItemMenu(menu, press(input::Action::Up)) && menu.cursor == 1);
	PT_CHECK(apps::stepItemMenu(menu, press(input::Action::Confirm)) == C::Register);
	PT_CHECK(apps::stepItemMenu(menu, press(input::Action::Cancel)) == C::Cancel &&
			 menu.sounds == std::vector<std::uint16_t>{apps::kPocketChoiceSound});
	PT_CHECK(!apps::stepItemMenu(menu, {}) && menu.sounds.empty());
}

void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("pocket_screen_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	const fs::Tree tree(*image);
	// The harness's cases (pockets_menu.py), from the ROM's records.
	auto records = apps::readItemRecords(tree);
	PT_CHECK(records.has_value() && records->size() == formats::item::itemCount);
	if (records) {
		using C = apps::ItemChoice;
		using formats::Pocket;
		const auto &r = *records;
		PT_CHECK(apps::itemChoices(r[79], Pocket::items, 79, 0) == (std::vector{C::Use, C::Give, C::Trash, C::Cancel}));
		PT_CHECK(apps::itemChoices(r[92], Pocket::items, 92, 0) == (std::vector{C::Give, C::Trash, C::Cancel}));
		PT_CHECK(apps::itemChoices(r[420], Pocket::machines, 420, 0) == (std::vector{C::Use, C::Cancel}));
		PT_CHECK(apps::itemChoices(r[149], Pocket::berries, 149, 0) ==
				 (std::vector{C::CheckTag, C::Use, C::Give, C::Trash, C::Cancel}));
		PT_CHECK(apps::itemChoices(r[137], Pocket::mail, 137, 0) == (std::vector{C::Check, C::Give, C::Trash, C::Cancel}));
		PT_CHECK(apps::itemChoices(r[450], Pocket::key, 450, 0) == (std::vector{C::Use, C::Register, C::Cancel}));
		PT_CHECK(apps::itemChoices(r[449], Pocket::key, 449, 0) == (std::vector{C::Open, C::Register, C::Cancel}));
		PT_CHECK(apps::itemChoices(r[450], Pocket::key, 450, 450) == (std::vector{C::Use, C::Deselect, C::Cancel}));
	}
	auto art = apps::readPocketArt(tree);
	PT_CHECK(art.has_value());
	if (!art) {
		return;
	}
	const sim::bag::Bag bag = twelve();
	apps::PocketScreen s = apps::openPocketScreen({}, bag);
	auto icon = apps::readItemIcon(tree, *art, apps::shownItem(bag, s));
	PT_CHECK(icon.has_value() && apps::shownItem(bag, s) == std::uint16_t{17});
	PT_CHECK(apps::readItemIcon(tree, *art, std::nullopt).has_value() && !apps::readItemIcon(tree, *art, 0xFFF0));
	const render::Picture first = apps::pocketPicture(*art, bag, s, icon ? &*icon : nullptr);
	PT_CHECK(first.extent.width == 256 && first.extent.height == 192);
	bool opaque = true;
	for (std::size_t i = 3; i < first.rgba.size(); i += 4) {
		opaque = opaque && first.rgba[i] == 255;
	}
	PT_CHECK(opaque);
	(void)apps::stepPocketScreen(s, bag, press(input::Action::Down));
	const render::Picture second = apps::pocketPicture(*art, bag, s, icon ? &*icon : nullptr);
	const auto pixel = [](const render::Picture &p, std::size_t x, std::size_t y) {
		return std::vector<std::uint8_t>(p.rgba.begin() + static_cast<std::ptrdiff_t>((y * 256 + x) * 4),
										 p.rgba.begin() + static_cast<std::ptrdiff_t>((y * 256 + x) * 4 + 4));
	};
	PT_CHECK(pixel(first, 180, 16) != pixel(second, 180, 16) && pixel(first, 180, 46) != pixel(second, 180, 46));
}

}  // namespace

int main() {
	list();
	pockets();
	memory();
	itemMenu();
	playersRom();
	return test::finish("pocket_screen_test");
}
