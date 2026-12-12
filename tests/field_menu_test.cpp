// The field's menus (docs/design/field-menus.md) on synthetic art: the window's frame and fill, the YES/NO menu's words
// and cursor, and the signboard's frame, picture, window and letters; with PT_ROM, the art read from the player's ROM.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "apps/field_menu.h"
#include "apps/menu_draw.h"
#include "assets/battle_art.h"
#include "sim/bag.h"
#include "sim/eggs.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace {

std::array<std::uint8_t, 4> rgba(std::uint16_t c) {
	const auto five = [&](int shift) { return static_cast<std::uint8_t>((c >> shift & 31) << 3 | (c >> shift & 31) >> 2); };
	return {five(0), five(5), five(10), 255};
}

std::array<std::uint8_t, 4> at(const render::Picture &p, std::uint32_t x, std::uint32_t y) {
	const std::size_t i = (std::size_t{y} * p.extent.width + x) * 4;
	return {p.rgba[i], p.rgba[i + 1], p.rgba[i + 2], p.rgba[i + 3]};
}

// Frame tile t is all colour t + 1; colour n of the frame is n x 1000, of the window n x 2000 + 1.
apps::MenuArt art() {
	apps::MenuArt a;
	a.frame.bits = 4;
	for (std::uint8_t t = 0; t < 9; ++t) {
		const auto v = static_cast<std::uint8_t>((t + 1) | (t + 1) << 4);
		a.frame.data.insert(a.frame.data.end(), 32, v);
	}
	for (std::uint16_t n = 0; n < 16; ++n) {
		a.frameColors[n] = static_cast<std::uint16_t>(n * 1000);
		a.windowColors[n] = static_cast<std::uint16_t>(n * 2000 + 1);
	}
	return a;
}

// Every glyph one ink pixel at its top left, 8 wide.
formats::Font font() {
	formats::Font f;
	f.glyphs.resize(0x120);
	f.widths.assign(0x120, 8);
	for (auto &g : f.glyphs) {
		g[0] = 1;
	}
	return f;
}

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
	PT_CHECK(apps::listTop(0, 7) == 0 && apps::listTop(0, 8) == 1 && apps::listTop(2, 6) == 2 && apps::listTop(2, 1) == 1);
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

input::Actions press(input::Action a) {
	input::Actions out;
	out.set(static_cast<std::size_t>(a));
	return out;
}

// How many of `menu`'s opaque pixels the scene drawn at `at` does not show.
std::size_t differing(const render::Picture &drawn, const render::Picture &menu, std::array<std::uint32_t, 2> at) {
	std::size_t differ = 0;
	for (std::uint32_t y = 0; y < menu.extent.height; ++y) {
		for (std::uint32_t x = 0; x < menu.extent.width; ++x) {
			const std::size_t m = (std::size_t{y} * menu.extent.width + x) * 4;
			const std::size_t d = ((std::size_t{at[1]} + y) * drawn.extent.width + at[0] + x) * 4;
			if (menu.rgba[m + 3] == 255 && !std::equal(&menu.rgba[m], &menu.rgba[m + 3], &drawn.rgba[d])) {
				++differ;
			}
		}
	}
	return differ;
}

// The menus in play, on a software device: the scripts' YES/NO cursor and a board with a message, drawn over Route 201
// by PlayDrawing, show their pictures pixel for pixel in their places; the board takes the message box's.
void drawnInPlay(const rom::Image &image) {
	const fs::Tree tree(image);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(render::Error{"no device"});
	PT_CHECK(renderer.has_value());
	if (!renderer) {
		return;
	}
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.party = {sim::battle::Battler{.species = 387, .level = 5, .hp = 20, .maxHp = 20}};
	auto game = apps::Game::create(image, options);
	auto drawing = apps::PlayDrawing::create(*renderer, image, tree, nullptr, options);
	auto menus = apps::FieldMenus::create(tree);
	auto art = apps::readMenuArt(tree);
	auto boardArt = apps::readBoardArt(tree);
	auto textArt = apps::readMessageArt(tree);
	auto fonts = tree.archive("graphic/pl_font.narc");
	auto fontFile = fonts ? fonts->member(0) : std::unexpected(fonts.error());
	auto font = fontFile ? formats::readFont(*fontFile) : std::unexpected(fontFile.error());
	auto banks = tree.archive("msgdata/pl_msg.narc");
	auto bankFile = banks ? banks->member(apps::kYesNoBank) : std::unexpected(banks.error());
	auto bank = bankFile && font ? formats::readBank(*bankFile, font->glyphs.size()) : std::unexpected(rom::Error{"no bank"});
	PT_CHECK(game && drawing && menus && art && boardArt && textArt && bank);
	if (!game || !drawing || !menus || !art || !boardArt || !textArt || !bank) {
		return;
	}
	const auto words = [&](std::uint16_t entry) {
		std::vector<std::uint16_t> out;
		for (const formats::Token &t : (*bank)[entry].tokens) {
			if (t.kind == formats::Token::Kind::Character) {
				out.push_back(t.code);
			}
		}
		return out;
	};
	script::ScriptState scripts;
	scripts.choice = 1;
	scripts.board = script::Board{.style = 0, .picture = 0, .request = 3, .frames = 2};
	apps::MessageBox box;
	box.shown = script::Message{apps::kYesNoBank, apps::kYesEntry};
	PT_CHECK(apps::FieldMenus::boardShown(scripts, box) && !apps::FieldMenus::boardShown(scripts, {}));
	auto overlays = menus->overlays(*renderer, scripts, box);
	PT_CHECK(overlays && overlays->size() == 2 && (*overlays)[0].at == (std::array<float, 2>{0, 144}) &&
			 (*overlays)[1].at == (std::array<float, 2>{192, 96}) && (*overlays)[1].size == (std::array<float, 2>{64, 48}));
	if (!overlays || overlays->size() != 2) {
		return;
	}
	auto scene = (*drawing)->at((*game)->state(), 4.0f / 3, {}, *overlays);
	auto drawn = scene ? renderer->render(*scene) : std::unexpected(render::Error{scene.error().message});
	PT_CHECK(drawn && drawn->extent == render::kDsScreen);
	if (!drawn || drawn->extent != render::kDsScreen) {
		return;
	}
	const render::Picture yesNo = apps::yesNoPicture(*art, *font, words(apps::kYesEntry), words(apps::kNoEntry), 1);
	auto picture = apps::readBoardPicture(tree, 0, 0);
	const render::Picture text = apps::messagePicture((*bank)[apps::kYesEntry], 0, *font, *textArt, {});
	const render::Picture board = apps::boardPicture(*boardArt, picture ? &*picture : nullptr, 0, text, *textArt);
	PT_CHECK(differing(*drawn, yesNo, {192, 96}) == 0 && differing(*drawn, board, {0, 144}) == 0);
	std::printf("field_menu_test: YES/NO and the board drawn in play, %zu and %zu pixels differ\n",
				differing(*drawn, yesNo, {192, 96}), differing(*drawn, board, {0, 144}));
	menus->forget();

	// A script's menu at tile (1, 1) with bank 361's entries 0-2, the cursor on the second.
	{
		script::ScriptState menuScripts;
		menuScripts.menu = script::Menu{.x = 1, .y = 1, .cursor = 1, .bank = apps::kYesNoBank,
										 .options = {{0, 0}, {1, 1}, {2, 2}}, .shown = true};
		auto menuOverlays = menus->overlays(*renderer, menuScripts, {});
		PT_CHECK(menuOverlays && menuOverlays->size() == 1 && (*menuOverlays)[0].at == (std::array<float, 2>{0, 0}));
		if (menuOverlays && menuOverlays->size() == 1) {
			auto menuScene = (*drawing)->at((*game)->state(), 4.0f / 3, {}, *menuOverlays);
			auto menuDrawn = menuScene ? renderer->render(*menuScene) : std::unexpected(render::Error{menuScene.error().message});
			const render::Picture menu = apps::scriptMenuPicture(*art, *font, {words(0), words(1), words(2)}, {.cursor = 1});
			PT_CHECK(menuDrawn && differing(*menuDrawn, menu, {0, 0}) == 0);
			std::printf("field_menu_test: a script's menu drawn in play, %zu pixels differ\n",
						menuDrawn ? differing(*menuDrawn, menu, {0, 0}) : 0);
		}
		menus->forget();
	}

	// A black fade at its end hides the whole screen, the menus and the box with it.
	scripts.fade = script::Fade{.steps = 1, .stepFrames = 1, .elapsed = 2};
	overlays = menus->overlays(*renderer, scripts, box);
	PT_CHECK(overlays && overlays->size() == 3 && (*overlays)[2].size == (std::array<float, 2>{256, 192}));
	if (overlays) {
		scene = (*drawing)->at((*game)->state(), 4.0f / 3, {}, *overlays);
		drawn = scene ? renderer->render(*scene) : std::unexpected(render::Error{scene.error().message});
		render::Picture black{render::kDsScreen, std::vector<std::uint8_t>(256 * 192 * 4, 0)};
		for (std::size_t i = 3; i < black.rgba.size(); i += 4) {
			black.rgba[i] = 255;
		}
		PT_CHECK(drawn && differing(*drawn, black, {0, 0}) == 0);
	}
	menus->forget();

	// The field menu on X, on Bag after Down; Bag is not there yet; B closes it. Not while a message shows.
	const std::vector<std::uint16_t> name{0x12B, 0x12C};
	auto withName = apps::FieldMenus::create(tree, name);
	auto list = apps::readMenuArt(tree, apps::MenuStyle::List);
	auto entriesFile = banks->member(apps::kFieldMenuBank);
	auto entries = entriesFile ? formats::readBank(*entriesFile, font->glyphs.size()) : std::unexpected(entriesFile.error());
	PT_CHECK(withName && list && entries && entries->size() > 6);
	if (!withName || !list || !entries || entries->size() <= 6) {
		return;
	}
	using input::Action;
	PT_CHECK(!withName->step(**game, {}) && !withName->menu());
	PT_CHECK(withName->step(**game, press(Action::Menu)) && withName->menu() && withName->menu()->cursor == 0);
	using Sounds = std::vector<std::uint16_t>;
	PT_CHECK(withName->sounds() == Sounds{apps::kOpenSound});
	PT_CHECK(withName->menu()->entries.size() == 6);  // the party's first member: Pokémon is shown
	PT_CHECK(withName->step(**game, press(Action::Down)) && withName->menu()->cursor == 1);
	PT_CHECK(withName->sounds() == Sounds{apps::kCursorSound});
	auto shown = withName->overlays(*renderer, {}, {});
	PT_CHECK(shown && shown->size() == 1 && (*shown)[0].at == (std::array<float, 2>{152, 0}) &&
			 (*shown)[0].size == (std::array<float, 2>{104, 160}));
	if (!shown || shown->size() != 1) {
		return;
	}
	scene = (*drawing)->at((*game)->state(), 4.0f / 3, {}, *shown);
	drawn = scene ? renderer->render(*scene) : std::unexpected(render::Error{scene.error().message});
	std::vector<std::vector<std::uint16_t>> rows;
	for (const std::size_t e : {1u, 2u}) {
		rows.push_back({});
		for (const formats::Token &t : (*entries)[e].tokens) {
			if (t.kind == formats::Token::Kind::Character) {
				rows.back().push_back(t.code);
			}
		}
	}
	rows.push_back(name);
	for (const std::size_t e : {4u, 5u, 6u}) {
		rows.push_back({});
		for (const formats::Token &t : (*entries)[e].tokens) {
			if (t.kind == formats::Token::Kind::Character) {
				rows.back().push_back(t.code);
			}
		}
	}
	const render::Picture menu = apps::fieldMenuPicture(*list, *font, rows, 1);
	PT_CHECK(drawn && differing(*drawn, menu, {152, 0}) == 0);
	// Bag opens the bag's screen over the whole screen, drawn as pocketPicture draws it; Cancel goes back to the menu,
	// which keeps the screen's place for the next opening (pocket-screen.md).
	PT_CHECK(withName->step(**game, press(Action::Confirm)) && withName->pockets() && !withName->menu()->notice);
	PT_CHECK(withName->sounds() == Sounds{apps::kChoiceSound});
	shown = withName->overlays(*renderer, {}, {});
	PT_CHECK(shown && shown->size() == 1 && (*shown)[0].size == (std::array<float, 2>{256, 192}));
	auto pocketArt = apps::readPocketArt(tree);
	PT_CHECK(pocketArt.has_value());
	if (shown && shown->size() == 1 && pocketArt && withName->pockets()) {
		auto closeIcon = apps::readItemIcon(tree, *pocketArt, apps::shownItem((*game)->wild().bag, *withName->pockets()));
		scene = (*drawing)->at((*game)->state(), 4.0f / 3, {}, *shown);
		drawn = scene ? renderer->render(*scene) : std::unexpected(render::Error{scene.error().message});
		PT_CHECK(closeIcon && drawn &&
				 differing(*drawn, apps::pocketPicture(*pocketArt, (*game)->wild().bag, *withName->pockets(), &*closeIcon),
						   {0, 0}) == 0);
	}
	PT_CHECK(withName->step(**game, press(Action::Right)) && withName->pockets()->at.pocket == 1);
	PT_CHECK(withName->sounds() == Sounds{apps::kPocketSound});
	PT_CHECK(withName->step(**game, press(Action::Cancel)) && !withName->pockets() && withName->menu()->cursor == 1);
	PT_CHECK(withName->sounds() == Sounds{apps::kPocketChoiceSound});
	PT_CHECK(withName->step(**game, press(Action::Confirm)) && withName->pockets()->at.pocket == 1);
	PT_CHECK(withName->step(**game, press(Action::Cancel)) && !withName->pockets());
	// Options opens the options screen over the whole screen; B with nothing changed closes it at once.
	PT_CHECK(withName->step(**game, press(Action::Down)) && withName->step(**game, press(Action::Down)) &&
			 withName->step(**game, press(Action::Down)) && withName->menu()->entries[withName->menu()->cursor] == apps::FieldEntry::Options &&
			 withName->step(**game, press(Action::Confirm)) && withName->optionsScreen());
	shown = withName->overlays(*renderer, {}, {});
	PT_CHECK(shown && shown->size() == 1 && (*shown)[0].size == (std::array<float, 2>{256, 192}));
	PT_CHECK(withName->step(**game, press(Action::Cancel)) && !withName->optionsScreen() && withName->menu() &&
			 !withName->takeOptions());
	// Pokémon opens the party screen over the whole screen, the first member chosen; CANCEL goes back to the menu.
	for (int i = 0; i < 4; ++i) {
		(void)withName->step(**game, press(Action::Up));
	}
	PT_CHECK(withName->menu()->cursor == 0);
	PT_CHECK(withName->step(**game, press(Action::Confirm)) && withName->party() == 0 && !withName->menu()->notice);
	PT_CHECK(withName->sounds() == Sounds{apps::kChoiceSound});
	shown = withName->overlays(*renderer, {}, {});
	PT_CHECK(shown && shown->size() == 1 && (*shown)[0].size == (std::array<float, 2>{256, 192}));
	auto partyArt = apps::readPartyArt(tree);
	auto names = banks->member(412);
	auto species = names ? formats::readBank(*names, font->glyphs.size()) : std::unexpected(names.error());
	PT_CHECK(partyArt && species && species->size() > 387);
	if (shown && shown->size() == 1 && partyArt && species && species->size() > 387) {
		std::vector<std::uint16_t> turtwig;
		for (const formats::Token &t : (*species)[387].tokens) {
			if (t.kind == formats::Token::Kind::Character) {
				turtwig.push_back(t.code);
			}
		}
		const std::vector<std::optional<apps::PartyMemberShown>> members{
			apps::PartyMemberShown{turtwig, std::nullopt, 5, 20, 20, 387}};
		auto icon = apps::readPartyIcon(tree, *partyArt, 387);
		PT_CHECK(icon.has_value() && !apps::readPartyIcon(tree, *partyArt, 201));  // Unown's forms are not read
		const std::array<const apps::PartyIcon *, 6> icons{icon ? &*icon : nullptr};
		scene = (*drawing)->at((*game)->state(), 4.0f / 3, {}, *shown);
		drawn = scene ? renderer->render(*scene) : std::unexpected(render::Error{scene.error().message});
		PT_CHECK(drawn && differing(*drawn, apps::partyPicture(*partyArt, members, 0, icons), {0, 0}) == 0);
		// Six frames on, the icon shows its second frame and hops.
		for (int f = 0; f < 6; ++f) {
			withName->step(**game, {});
		}
		shown = withName->overlays(*renderer, {}, {});
		scene = shown ? (*drawing)->at((*game)->state(), 4.0f / 3, {}, *shown) : std::unexpected(shown.error());
		drawn = scene ? renderer->render(*scene) : std::unexpected(render::Error{scene.error().message});
		PT_CHECK(drawn && differing(*drawn, apps::partyPicture(*partyArt, members, 0, icons, {1}), {0, 0}) == 0 &&
				 differing(*drawn, apps::partyPicture(*partyArt, members, 0, icons), {0, 0}) > 0);
		// The first panel is the sheet's top piece, the second the one below it, in the same colours with the cursor
		// on CANCEL (field-menus.md, Party screen).
		const std::vector<std::optional<apps::PartyMemberShown>> pair{members[0], members[0]};
		const render::Picture two = apps::partyPicture(*partyArt, pair, 2);
		std::size_t apart = 0;
		for (std::uint32_t y = 0; y < 48; ++y) {
			for (std::uint32_t x = 0; x < 128; ++x) {
				const std::size_t a = (std::size_t{y} * 256 + x) * 4, b = (std::size_t{y + 8} * 256 + x + 128) * 4;
				apart += !std::equal(&two.rgba[a], &two.rgba[a + 4], &two.rgba[b]);
			}
		}
		PT_CHECK(apart > 0);
	}
	PT_CHECK(withName->step(**game, press(Action::Down)) && withName->party() == 1);  // CANCEL, after the one member
	PT_CHECK(withName->sounds() == Sounds{apps::kChoiceSound});
	PT_CHECK(withName->step(**game, press(Action::Confirm)) && !withName->party() && withName->menu());
	PT_CHECK(withName->step(**game, press(Action::Confirm)) && withName->party() == 0);
	PT_CHECK(withName->step(**game, press(Action::Cancel)) && !withName->party() && withName->menu());
	// Save closes the menu and asks the caller for the save script (field-menus.md, Save).
	for (int i = 0; i < 3; ++i) {
		PT_CHECK(withName->step(**game, press(Action::Down)));
	}
	PT_CHECK(!withName->takeSave());
	PT_CHECK(withName->step(**game, press(Action::Confirm)) && !withName->menu() &&
			 withName->sounds() == Sounds{apps::kChoiceSound});
	PT_CHECK(withName->takeSave() && !withName->takeSave());
	withName->forget();
	// The save prompt's window: 13 tiles and its frame across, 8 rows and its frame down, 2 more with the Pokédex
	// row; Route 201's place byte names a place (its picture: tools/harness/menu_save.py).
	auto infoFile = banks->member(apps::kSaveInfoBank);
	auto info = infoFile && font ? formats::readBank(*infoFile, font->glyphs.size()) : std::unexpected(rom::Error{"bank 534"});
	auto places = apps::placesOfZones(tree);
	PT_CHECK(info && art && places && places->size() > 342 && (*places)[342] != 0);
	if (info && art) {
		apps::SaveInfo saved{{0x12B}, {0x12B}, 1, std::nullopt, 0, 13};
		const render::Picture plain = apps::saveInfoPicture(*art, *font, *info, saved);
		saved.seen = 12;
		const render::Picture dex = apps::saveInfoPicture(*art, *font, *info, saved);
		PT_CHECK(plain.extent.width == 120 && plain.extent.height == 80 && dex.extent.height == 96);
	}
	// 114's money box: 10 x 4 tiles and its frame, the amount drawn from the money given.
	auto moneyFile = banks->member(apps::kMoneyBoxBank);
	auto money = moneyFile && font ? formats::readBank(*moneyFile, font->glyphs.size()) : std::unexpected(rom::Error{"bank 543"});
	PT_CHECK(money && money->size() > apps::kMoneyAmount);
	if (money && art) {
		const render::Picture poor = apps::moneyBoxPicture(*art, *font, *money, 0);
		const render::Picture rich = apps::moneyBoxPicture(*art, *font, *money, 123456);
		PT_CHECK(poor.extent.width == 96 && poor.extent.height == 48 && poor.rgba != rich.rgba);
		PT_CHECK(apps::moneyBoxPicture(*art, *font, *money, 123456).rgba == rich.rgba);
	}
	// 285's floor box: 11 x 4 tiles and its frame, the floor drawn from what is given (the game's picture:
	// tools/harness/field_floor_box.py).
	auto floorFile = banks->member(apps::kYesNoBank);
	auto floors = floorFile && font ? formats::readBank(*floorFile, font->glyphs.size()) : std::unexpected(rom::Error{"bank 361"});
	PT_CHECK(floors && floors->size() > apps::kFloorTitleEntry);
	if (floors && art) {
		const std::vector<std::uint16_t> title = apps::characters((*floors)[apps::kFloorTitleEntry]);
		const render::Picture bare = apps::floorBoxPicture(*art, *font, title, {});
		const render::Picture first = apps::floorBoxPicture(*art, *font, title, std::vector<std::uint16_t>{0x122});
		PT_CHECK(bare.extent.width == 104 && bare.extent.height == 48 && bare.rgba != first.rgba);
	}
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
}

// The party screen's member menu on Route 201 (field-movement.md, From the party menu): a member's Flash, Fly and
// Teleport; Teleport picked, the check allows it, the menus close and the warp to home's outside tile comes on frame 405.
void partyUses(const rom::Image &image) {
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.party = {sim::battle::Battler{.species = 387, .level = 20, .hp = 50, .maxHp = 50}};
	options.party[0].moves = {148, 19, 100, 33};
	auto game = apps::Game::create(image, options);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(game && menus);
	if (!game || !menus) {
		return;
	}
	const auto press = [&](input::Action a) {
		input::Actions pressed;
		pressed.set(static_cast<std::size_t>(a));
		return menus->step(**game, pressed);
	};
	PT_CHECK(press(input::Action::Menu) && press(input::Action::Confirm) && menus->party() == 0u);
	PT_CHECK(press(input::Action::Confirm) && menus->memberMenu());
	if (!menus->memberMenu()) {
		return;
	}
	const std::vector<std::pair<sim::PartyUse, std::uint16_t>> uses{
		{sim::PartyUse::Flash, 148}, {sim::PartyUse::Fly, 19}, {sim::PartyUse::Teleport, 100}};
	PT_CHECK(menus->memberMenu()->uses == uses);
	PT_CHECK(press(input::Action::Down) && press(input::Action::Down) && press(input::Action::Confirm));
	const auto picked = menus->takeUse();
	PT_CHECK(picked == (std::pair{sim::PartyUse::Teleport, std::uint8_t{0}}) && menus->memberMenu());
	if (!picked) {
		return;
	}
	auto check = (*game)->checkUse(picked->first);
	PT_CHECK(check == sim::UseCheck::Allowed);
	menus->answerUse(*check);
	PT_CHECK(!menus->memberMenu() && !menus->party() && !menus->menu());
	PT_CHECK((*game)->use(picked->first, picked->second).has_value());
	for (int frame = 1; frame < sim::teleportFrames; ++frame) {
		PT_CHECK((*game)->step({}).has_value());
	}
	PT_CHECK((*game)->state().zone == 342);
	PT_CHECK((*game)->step({}).has_value());
	PT_CHECK((*game)->state().zone == 411 && (*game)->state().x == 116 && (*game)->state().z == 886);
	std::printf("field_menu_test: Teleport from the member menu: zone %u (%d, %d)\n", (*game)->state().zone,
				(*game)->state().x, (*game)->state().z);
}

// Fly from the member menu on Route 201 with every badge and Twinleaf open (town-map.md): the map opens on the player's block, B brings
// the party screen back, and down then A on Twinleaf lands there on frame 346.
// 428's scene in play (field-menus.md, The hatch scene): the menus open it as 428 waits, its cry starts at +424, and
// NO closes it with no nickname, the egg hatched; YES opens the naming screen for it.
void hatchInPlay(const rom::Image &image, bool yes) {
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.facing = sim::Facing::Right;
	sim::battle::Battler lead{.species = 393, .level = 6, .hp = 23, .maxHp = 23};
	sim::battle::Battler egg{.species = 387, .level = sim::wild::kEggLevel, .hp = 11, .maxHp = 11};
	egg.personality = 0xE66;
	egg.egg = true;
	options.party = {lead, egg};
	options.eggSteps = sim::eggs::kCycleSteps - 1;
	auto game = apps::Game::create(image, options);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(game && menus);
	if (!game || !menus) {
		return;
	}
	std::vector<std::string> errors;
	const auto press = [&](std::optional<input::Action> a) {
		input::Actions pressed;
		if (a) {
			pressed.set(static_cast<std::size_t>(*a));
		}
		return apps::stepMenusInPlay(*menus, **game, pressed, pressed, errors);
	};
	for (int frames = 0; frames < 60 && (*game)->scripts().number != sim::eggs::kHatchScript; ++frames) {
		PT_CHECK((*game)->step({.dx = 1}));
	}
	for (int frames = 0; frames < 3000 && !menus->hatch(); ++frames) {
		if (!press(std::nullopt)) {
			PT_CHECK((*game)->step({}, frames % 8 == 0, false));
		}
	}
	PT_CHECK(menus->hatch() && (*game)->scripts().screen == script::Screen::Hatch && (*game)->wild().party[1].egg);
	std::uint32_t cry = 0;
	for (int frames = 0; frames < 2000 && menus->hatch(); ++frames) {
		const bool listed = menus->hatch()->list().has_value();
		PT_CHECK(press(listed ? std::optional(yes ? input::Action::Confirm : input::Action::Cancel) : std::nullopt));
		if (menus->hatchCry() == egg.species) {
			cry = menus->hatch() ? menus->hatch()->frame() : 0;
		}
	}
	PT_CHECK(cry == apps::kHatchCryFrame && errors.empty());
	if (yes) {
		PT_CHECK(menus->naming().has_value() && (*game)->scripts().screen == script::Screen::Hatch);
		return;
	}
	PT_CHECK(!menus->naming() && !(*game)->scripts().screen && !(*game)->wild().party[1].egg);
	PT_CHECK((*game)->wild().party[1].nickname[0] != 0x12B);
}

// 176's game clear opens the Hall of Fame over the field (field-menus.md, The Hall of Fame): the party's members that
// are not eggs, each with its cry; A ends it once the party stands, and black stays after it.
void fameInPlay(const rom::Image &image) {
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	sim::battle::Battler lead{.species = 393, .level = 6, .hp = 23, .maxHp = 23};
	sim::battle::Battler egg{.species = 387, .level = sim::wild::kEggLevel, .hp = 11, .maxHp = 11};
	egg.egg = true;
	options.party = {lead, egg};
	options.scripts.screen = script::Screen::GameClear;
	auto game = apps::Game::create(image, options);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(game && menus);
	if (!game || !menus) {
		return;
	}
	std::vector<std::string> errors;
	std::vector<std::uint16_t> cries;
	for (int frames = 0; frames < 2000 && !menus->fameEnded(); ++frames) {
		input::Actions pressed;
		if (frames % 30 == 0) {
			pressed.set(static_cast<std::size_t>(input::Action::Confirm));
		}
		PT_CHECK(apps::stepMenusInPlay(*menus, **game, pressed, pressed, errors));
		PT_CHECK(menus->fame() || menus->fameEnded());
		if (menus->fame() && menus->fame()->members().size() != 1) {
			PT_CHECK(false);
			break;
		}
		if (menus->fameCry()) {
			cries.push_back(*menus->fameCry());
		}
	}
	PT_CHECK(menus->fameEnded() && !menus->fame() && errors.empty());
	PT_CHECK(cries == std::vector<std::uint16_t>{lead.species});
	// The credits follow; A on FIN fades it out and ends them (field-menus.md, The credits).
	PT_CHECK(menus->credits().has_value());
	constexpr int kFinShown = 16614, kFinFade = 84;
	for (int frames = 0; frames <= kFinShown + kFinFade && menus->credits(); ++frames) {
		input::Actions pressed;
		if (frames == kFinShown) {
			pressed.set(static_cast<std::size_t>(input::Action::Confirm));
		}
		PT_CHECK(apps::stepMenusInPlay(*menus, **game, pressed, pressed, errors));
	}
	PT_CHECK(!menus->credits() && menus->creditsEnded() && errors.empty());
}

void flyByMap(const rom::Image &image) {
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.badges = 0xFF;
	options.party = {sim::battle::Battler{.species = 387, .level = 20, .hp = 50, .maxHp = 50}};
	options.party[0].moves = {19, 33, 0, 0};
	PT_CHECK(script::setFlag(options.scripts, sim::firstTownFlag, true).has_value());  // Twinleaf open
	auto game = apps::Game::create(image, options);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(game && menus);
	if (!game || !menus) {
		return;
	}
	// As pt_play runs the menus (apps::stepMenusInPlay), the game making what they hand on.
	std::vector<std::string> errors;
	const auto press = [&](std::optional<input::Action> a, const input::Actions &held = {}) {
		input::Actions pressed;
		if (a) {
			pressed.set(static_cast<std::size_t>(*a));
		}
		return apps::stepMenusInPlay(*menus, **game, pressed, held, errors);
	};
	using input::Action;
	const auto openMap = [&] {
		PT_CHECK(press(Action::Menu) && press(Action::Confirm) && press(Action::Confirm) && press(Action::Confirm));
	};
	openMap();
	PT_CHECK(menus->townMap() && menus->townMap()->x == 3 && menus->townMap()->z == 26 && menus->party() == 0u);
	// Keys do nothing on the way in; B from kMapInput closes, the menus keeping every frame until the party is back.
	for (std::uint16_t age = 2; age < apps::kMapInput; ++age) {
		PT_CHECK(press(Action::Cancel) && menus->townMap() && menus->townMap()->ending == apps::TownMapEnd::None);
	}
	PT_CHECK(press(Action::Cancel) && menus->townMap() && menus->townMap()->ending == apps::TownMapEnd::Closed);
	for (std::uint16_t closing = 2; closing < apps::kMapPartyBack + 2 * apps::kMapCoverSteps - 1; ++closing) {
		PT_CHECK(press(std::nullopt) && menus->townMap());
	}
	PT_CHECK(press(std::nullopt) && !menus->townMap() && menus->party() == 0u);
	PT_CHECK(press(Action::Cancel) && press(Action::Cancel));
	PT_CHECK(!menus->party() && !menus->menu());
	openMap();
	for (std::uint16_t age = 2; age < apps::kMapInput; ++age) {
		PT_CHECK(press(std::nullopt));
	}
	input::Actions down;
	down.set(static_cast<std::size_t>(Action::Down));
	PT_CHECK(press(std::nullopt, down));
	for (int f = 0; f < 10; ++f) {
		PT_CHECK(press(std::nullopt));
	}
	PT_CHECK(menus->townMap() && menus->townMap()->z == 27 && menus->townMap()->selected == 0u);
	// The use is made on the A; the field runs under the map's way out.
	PT_CHECK(press(Action::Confirm) && menus->townMap() && !menus->party() && !menus->takeFly());
	PT_CHECK(errors.empty());
	for (int frame = 1; frame < sim::flyFrames; ++frame) {
		PT_CHECK(!press(std::nullopt) && (*game)->step({}).has_value());
	}
	PT_CHECK(!menus->townMap());
	PT_CHECK((*game)->state().zone == 342);
	PT_CHECK((*game)->step({}).has_value());
	PT_CHECK((*game)->state().zone == 411 && (*game)->state().x == 116 && (*game)->state().z == 886);
}

// The Pokédex in play (pokedex-screen.md): given, it is the menu's first entry; Confirm opens the list page over the
// whole screen, Confirm on Turtwig its entry page, Right its area page and Left back, Cancel goes back to the list and
// then to the menu. Each page is drawn as dexListPicture, dexEntryPicture and dexAreaPicture draw it, with Turtwig's
// front sprite, the area page at night for the clock's 21:00.
void dexInPlay(const rom::Image &image) {
	const fs::Tree tree(image);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(render::Error{"no device"});
	PT_CHECK(renderer.has_value());
	if (!renderer) {
		return;
	}
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.party = {sim::battle::Battler{.species = 387, .level = 5, .hp = 20, .maxHp = 20}};
	options.scripts.dexGiven = true;
	sim::dex::mark(options.dexSeen, 387);
	sim::dex::mark(options.dexSeen, 390);
	sim::dex::mark(options.dexCaught, 387);
	options.hour = 21;
	auto game = apps::Game::create(image, options);
	auto drawing = apps::PlayDrawing::create(*renderer, image, tree, nullptr, options);
	auto menus = apps::FieldMenus::create(tree);
	auto art = apps::readDexArt(tree);
	auto page = apps::readDexEntryArt(tree);
	auto areaArt = page ? apps::readDexAreaArt(tree, *page) : std::unexpected(page.error());
	auto sprite = assets::pokemonSprite(tree, {387});
	PT_CHECK(game && drawing && menus && art && page && areaArt && sprite);
	if (!game || !drawing || !menus || !art || !page || !areaArt || !sprite) {
		return;
	}
	const formats::Image *sheet = &sprite->picture;
	using input::Action;
	const auto shownIs = [&](const render::Picture &expected) {
		auto shown = menus->overlays(*renderer, {}, {});
		if (!shown || shown->size() != 1 || (*shown)[0].size != std::array<float, 2>{256, 192}) {
			return false;
		}
		auto scene = (*drawing)->at((*game)->state(), 4.0f / 3, {}, *shown);
		auto drawn = scene ? renderer->render(*scene) : std::unexpected(render::Error{scene.error().message});
		return drawn && differing(*drawn, expected, {0, 0}) == 0;
	};
	PT_CHECK(menus->step(**game, press(Action::Menu)) && menus->menu());
	PT_CHECK(menus->menu()->entries.size() == 7 && menus->menu()->entries[0] == apps::FieldEntry::Pokedex);
	PT_CHECK(menus->menu()->cursor == 1);  // on Pokémon, the entry chosen last
	PT_CHECK(menus->step(**game, press(Action::Up)) && menus->step(**game, press(Action::Confirm)) && menus->dex());
	if (!menus->dex()) {
		return;
	}
	auto list = apps::openDexScreen(*art, options.dexSeen, options.dexCaught, false);
	PT_CHECK(list && menus->dex()->listing == list->listing && menus->dex()->listing.rows.size() == 4);
	PT_CHECK(list && shownIs(apps::dexListPicture(*art, *list, sheet)));
	PT_CHECK(menus->step(**game, press(Action::Confirm)) && menus->dex()->entry && menus->dexEntry());
	auto banks = sim::dex::entryText(formats::dex::Record(), 2);
	auto turtwig = banks ? apps::readDexEntry(tree, *art, 387, 1, true, false, {12, 12}, *banks)
						 : std::unexpected(banks.error());
	PT_CHECK(turtwig && menus->dexEntry() && menus->dexEntry()->types == turtwig->types &&
			 shownIs(apps::dexEntryPicture(*art, *page, *turtwig, sheet)));
	PT_CHECK(menus->step(**game, press(Action::Right)) && menus->dex()->area && menus->dexArea());
	auto area = apps::dexArea(*areaArt, 387, 2, false);
	if (area) {
		apps::blinkDexArea(*area, 0);
	}
	PT_CHECK(area && menus->dexArea() && menus->dexArea()->unknown && shownIs(apps::dexAreaPicture(*art, *page, *areaArt, *area, sheet)));
	for (int i = 0; i < 40; ++i) {
		PT_CHECK(menus->step(**game, {}));
	}
	if (area) {
		apps::blinkDexArea(*area, 40);
	}
	PT_CHECK(area && menus->dexArea() && menus->dexArea()->blend == 12 && shownIs(apps::dexAreaPicture(*art, *page, *areaArt, *area, sheet)));
	PT_CHECK(menus->step(**game, press(Action::Left)) && !menus->dex()->area && !menus->dexArea() && menus->dexEntry());
	PT_CHECK(turtwig && shownIs(apps::dexEntryPicture(*art, *page, *turtwig, sheet)));
	PT_CHECK(menus->step(**game, press(Action::Cancel)) && menus->dex() && !menus->dex()->entry && !menus->dexEntry());
	PT_CHECK(list && shownIs(apps::dexListPicture(*art, *list, sheet)));
	PT_CHECK(menus->step(**game, press(Action::Cancel)) && !menus->dex() && menus->menu() &&
			 menus->menu()->cursor == 0);
	menus->forget();
}

// The trainer card from the field menu's player entry: its front as the card screen draws it from play's save, a turn
// to the back on Confirm, and Cancel back to the menu.
void cardInPlay(const rom::Image &image) {
	const fs::Tree tree(image);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(render::Error{"no device"});
	PT_CHECK(renderer.has_value());
	if (!renderer) {
		return;
	}
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.playerName = {0x12B, 0x12B, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};
	options.trainerId = 29045;
	options.money = 3500;
	options.playTime.minutes = 13;
	auto game = apps::Game::create(image, options);
	auto drawing = apps::PlayDrawing::create(*renderer, image, tree, nullptr, options);
	auto menus = apps::FieldMenus::create(tree);
	auto art = apps::readCardArt(tree);
	auto dex = apps::readDexArt(tree);
	PT_CHECK(game && drawing && menus && art && dex);
	if (!game || !drawing || !menus || !art || !dex) {
		return;
	}
	using input::Action;
	const auto shownIs = [&](const render::Picture &expected) {
		auto shown = menus->overlays(*renderer, {}, {});
		if (!shown || shown->size() != 1 || (*shown)[0].size != std::array<float, 2>{256, 192}) {
			return false;
		}
		auto scene = (*drawing)->at((*game)->state(), 4.0f / 3, {}, *shown);
		auto drawn = scene ? renderer->render(*scene) : std::unexpected(render::Error{scene.error().message});
		return drawn && differing(*drawn, expected, {0, 0}) == 0;
	};
	auto card = sim::card::build((*game)->liveSave(), dex->regional);
	PT_CHECK(card && card->id == 29045 && card->money == 3500 && card->minutes == 13 && !card->dex);
	if (!card) {
		return;
	}
	PT_CHECK(menus->step(**game, press(Action::Menu)) && menus->menu());
	const auto &entries = menus->menu()->entries;
	const auto player = std::ranges::find(entries, apps::FieldEntry::Player);
	PT_CHECK(player != entries.end());
	while (menus->menu() && menus->menu()->cursor < static_cast<std::size_t>(player - entries.begin())) {
		(void)menus->step(**game, press(Action::Down));
	}
	PT_CHECK(menus->step(**game, press(Action::Confirm)) && menus->card());
	if (!menus->card()) {
		return;
	}
	PT_CHECK(menus->card()->card == *card);
	PT_CHECK(std::ranges::find(menus->sounds(), apps::kCardOpenSound) != menus->sounds().end());
	apps::CardScreen expected = apps::openCardScreen(*card);
	PT_CHECK(shownIs(apps::cardPicture(*art, expected)));
	PT_CHECK(menus->step(**game, press(Action::Confirm)) && menus->card()->flip == 1);
	for (int i = 0; i < 2 * apps::kCardFlipTicks && menus->card()->flip != 0; ++i) {
		(void)menus->step(**game, {});
	}
	PT_CHECK(menus->card()->back && menus->card()->flip == 0);
	expected = *menus->card();
	PT_CHECK(shownIs(apps::cardPicture(*art, expected)));
	// Down shows the badge case; Confirm opens its lid with its sound, each frame drawn as badgeCasePicture draws it.
	for (int i = 0; i < 2 && !menus->card()->showCase; ++i) {
		(void)menus->step(**game, press(Action::Down));
	}
	PT_CHECK(menus->card()->showCase && shownIs(apps::badgeCasePicture(*art, *menus->card())));
	bool lidSound = false;
	for (int i = 0; i < 64 && menus->card()->lid < apps::kCardLidSteps; ++i) {
		(void)menus->step(**game, i == 0 ? press(Action::Confirm) : input::Actions{});
		lidSound = lidSound || std::ranges::find(menus->sounds(), apps::kCardLidSound) != menus->sounds().end();
	}
	PT_CHECK(lidSound && menus->card()->lid == apps::kCardLidSteps);
	PT_CHECK(shownIs(apps::badgeCasePicture(*art, *menus->card())));
	for (int i = 0; i < 2 && menus->card()->showCase; ++i) {
		(void)menus->step(**game, press(Action::Up));
	}
	PT_CHECK(!menus->card()->showCase && shownIs(apps::cardPicture(*art, *menus->card())));
	PT_CHECK(menus->step(**game, press(Action::Cancel)) && menus->card());  // not a tick
	PT_CHECK(menus->step(**game, {}) && !menus->card() && menus->menu());
	menus->forget();
}

// Options from the field menu in play: the screen as options_screen draws it; a new frame kept with YES reaches the
// game's options word and the message box's frame, and NO leaves the word as it was.
void optionsInPlay(const rom::Image &image) {
	const fs::Tree tree(image);
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
						   : std::unexpected(render::Error{"no device"});
	PT_CHECK(renderer.has_value());
	if (!renderer) {
		return;
	}
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.playerName = {0x12B, 0x12B, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};
	auto game = apps::Game::create(image, options);
	auto drawing = apps::PlayDrawing::create(*renderer, image, tree, nullptr, options);
	auto menus = apps::FieldMenus::create(tree);
	auto art = apps::readOptionsArt(tree);
	PT_CHECK(game && drawing && menus && art);
	if (!game || !drawing || !menus || !art) {
		return;
	}
	using input::Action;
	std::vector<std::string> errors;
	const auto step = [&](const input::Actions &pressed) { return apps::stepMenusInPlay(*menus, **game, pressed, {}, errors); };
	const auto open = [&] {
		PT_CHECK(step(press(Action::Menu)) && menus->menu());
		const auto &entries = menus->menu()->entries;
		const auto at = std::ranges::find(entries, apps::FieldEntry::Options);
		PT_CHECK(at != entries.end());
		while (menus->menu() && menus->menu()->cursor < static_cast<std::size_t>(at - entries.begin())) {
			(void)step(press(Action::Down));
		}
		PT_CHECK(step(press(Action::Confirm)) && menus->optionsScreen());
	};
	// To the frame row, one frame on, then B: the question, then YES/NO.
	const auto change = [&](Action answer) {
		for (int i = 0; i < 5; ++i) {
			(void)step(press(Action::Down));
		}
		PT_CHECK(step(press(Action::Right)) && menus->optionsScreen()->now.at(sim::options::Row::Frame) == 1);
		PT_CHECK(step(press(Action::Cancel)) && menus->optionsScreen()->question);
		for (int i = 0; i < 400 && menus->optionsScreen() && !menus->optionsScreen()->asking; ++i) {
			(void)step({});
		}
		PT_CHECK(menus->optionsScreen() && menus->optionsScreen()->asking == 0);
		if (answer == Action::Cancel) {
			PT_CHECK(step(press(Action::Down)) && menus->optionsScreen()->asking == 1);
			answer = Action::Confirm;
		}
		PT_CHECK(step(press(answer)) && !menus->optionsScreen() && menus->menu());
	};
	PT_CHECK((*game)->scripts().options == sim::options::kNewGameWord);
	open();
	auto shown = menus->overlays(*renderer, {}, {});
	auto scene = shown ? (*drawing)->at((*game)->state(), 4.0f / 3, {}, *shown) : std::unexpected(rom::Error{"no overlays"});
	auto drawn = scene ? renderer->render(*scene) : std::unexpected(render::Error{scene.error().message});
	PT_CHECK(drawn && differing(*drawn, apps::optionsPicture(*art, apps::openOptionsScreen(sim::options::kNewGameWord)), {0, 0}) == 0);
	change(Action::Cancel);
	PT_CHECK((*game)->scripts().options == sim::options::kNewGameWord && (*game)->box().frame == 0);
	(void)step(press(Action::Cancel));
	open();
	change(Action::Confirm);
	PT_CHECK((*game)->scripts().options == (sim::options::kNewGameWord | 1u << 10) && (*game)->box().frame == 1);
	PT_CHECK((*game)->liveSave().options == (sim::options::kNewGameWord | 1u << 10));
	PT_CHECK(errors.empty());
	menus->forget();
}

// 677's party screen in play (field-menus.md, Picking a member): it opens over the field on the script's wait, the
// cursor moves as the field menu's party screen's, and A on a member answers the script with it, B or A on CANCEL
// with none; no member menu opens.
void partyPickInPlay(const rom::Image &image) {
	const fs::Tree tree(image);
	for (const bool cancel : {false, true}) {
		apps::PlayOptions options;
		options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
		options.zone = 342;
		options.at = std::array<std::int32_t, 2>{115, 854};
		options.party = {sim::battle::Battler{.species = 387, .level = 20, .hp = 50, .maxHp = 50},
						 sim::battle::Battler{.species = 390, .level = 9, .hp = 25, .maxHp = 25}};
		options.scripts.partyScreen = true;
		auto game = apps::Game::create(image, options);
		auto menus = apps::FieldMenus::create(tree);
		PT_CHECK(game && menus);
		if (!game || !menus) {
			return;
		}
		std::vector<std::string> errors;
		const auto press = [&](std::optional<input::Action> a) {
			input::Actions pressed;
			if (a) {
				pressed.set(static_cast<std::size_t>(*a));
			}
			return apps::stepMenusInPlay(*menus, **game, pressed, {}, errors);
		};
		using input::Action;
		PT_CHECK(press(std::nullopt) && menus->picking() && menus->party() == 0u && !menus->menu());
		PT_CHECK(press(Action::Down) && menus->party() == 1u && (*game)->scripts().partyScreen);
		PT_CHECK(press(cancel ? Action::Cancel : Action::Confirm));
		PT_CHECK(!menus->party() && !menus->picking() && !menus->memberMenu() && errors.empty());
		const std::uint8_t want = cancel ? script::kNoPartyPick : 1;
		PT_CHECK(!(*game)->scripts().partyScreen && (*game)->scripts().partyPick == want);
		PT_CHECK(!press(std::nullopt) && !menus->party());  // the field has the frame again
	}
	std::printf("field_menu_test: 677's party screen picks a member and leaves with none\n");
}

// 187's screen in play (field-menus.md, Naming a member): keys only from kNamingKeysFrom frames after it opens; after
// OK it covers the field while it fades out, kNamingClosing frames. Its picture: black at first, then the member's icon
// left of the name's window and its gender sign right of it; after OK the prompt goes dark first.
// The bag's item menu in play (pocket-screen.md, The item menu): A on the Bicycle opens USE, REGISTER and CANCEL;
// REGISTER hands the item out and closes the menu; USE hands it out, a refusal shows in the bag until A, and an allowed
// use closes every menu.
void itemMenuInPlay(const rom::Image &image) {
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.bag[static_cast<std::size_t>(formats::Pocket::key)] = {{apps::kBicycle, 1}};
	auto game = apps::Game::create(image, options);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(game && menus);
	if (!game || !menus) {
		return;
	}
	using input::Action;
	using C = apps::ItemChoice;
	PT_CHECK(menus->step(**game, press(Action::Menu)) && menus->step(**game, press(Action::Confirm)) && menus->pockets());
	PT_CHECK(menus->step(**game, press(Action::Left)) && menus->pockets()->at.pocket == 7);
	PT_CHECK(menus->step(**game, press(Action::Confirm)) && menus->itemMenu() &&
			 menus->itemMenu()->choices == (std::vector{C::Use, C::Register, C::Cancel}));
	PT_CHECK(menus->sounds() == std::vector<std::uint16_t>{apps::kPocketChoiceSound});
	PT_CHECK(menus->step(**game, press(Action::Down)) && menus->step(**game, press(Action::Confirm)) && !menus->itemMenu());
	PT_CHECK(menus->takeRegister() == apps::kBicycle && !menus->takeRegister() && menus->pockets());
	PT_CHECK(menus->step(**game, press(Action::Confirm)) && menus->step(**game, press(Action::Cancel)) &&
			 !menus->itemMenu() && menus->pockets() && !menus->takeItemUse());
	PT_CHECK(menus->step(**game, press(Action::Confirm)) && menus->step(**game, press(Action::Confirm)));
	PT_CHECK(menus->takeItemUse() == apps::kBicycle && !menus->itemMenu());
	constexpr std::uint16_t kRefusalBank = 213, kRefusalEntry = 36;
	menus->answerItemUse(false, std::pair{kRefusalBank, kRefusalEntry});
	PT_CHECK(menus->pockets() && menus->step(**game, press(Action::Left)) && menus->pockets()->at.pocket == 7);
	PT_CHECK(menus->step(**game, press(Action::Confirm)) && !menus->itemMenu());  // the message goes
	PT_CHECK(menus->step(**game, press(Action::Confirm)) && menus->step(**game, press(Action::Confirm)) &&
			 menus->takeItemUse() == apps::kBicycle);
	menus->answerItemUse(true);
	PT_CHECK(!menus->pockets() && !menus->menu());

	// Through play's step: REGISTER sets the registered item; USE makes the Bicycle's check and rides, or keeps the bag
	// open with the refusal.
	std::vector<std::string> errors;
	const auto step = [&](Action a) { return apps::stepMenusInPlay(*menus, **game, press(a), {}, errors); };
	PT_CHECK(step(Action::Menu) && step(Action::Confirm) && menus->pockets() && menus->pockets()->at.pocket == 7);  // kept
	PT_CHECK(step(Action::Confirm) && step(Action::Down) && step(Action::Confirm) && (*game)->registered() == apps::kBicycle);
	const auto check = (*game)->checkBike();
	PT_CHECK(check.has_value() && step(Action::Confirm) && step(Action::Confirm) && errors.empty());
	if (check) {
		const bool allowed = *check == sim::BikeCheck::Allowed;
		PT_CHECK(menus->pockets().has_value() != allowed && ((*game)->state().ride == sim::Ride::Bike) == allowed);
		if (!allowed) {  // the refusal goes on A; DESELECT then clears the registered item
			PT_CHECK(step(Action::Confirm) && step(Action::Confirm) && menus->itemMenu() &&
					 menus->itemMenu()->choices[1] == C::Deselect && step(Action::Down) && step(Action::Confirm) &&
					 (*game)->registered() == 0);
		}
	}
}

// TRASH in play (pocket-screen.md, Trash): 2 of 15 Repels, YES; play's step takes them out of the bag when the
// answer is done, and A then closes it.
void trashInPlay(const rom::Image &image) {
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	constexpr std::uint16_t kRepel = 79, kStack = 15, kThrown = 2;
	options.bag[static_cast<std::size_t>(formats::Pocket::items)] = {{kRepel, kStack}};
	auto game = apps::Game::create(image, options);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(game && menus);
	if (!game || !menus) {
		return;
	}
	using input::Action;
	std::vector<std::string> errors;
	const auto step = [&](Action a) { return apps::stepMenusInPlay(*menus, **game, press(a), {}, errors); };
	const auto wait = [&] { return apps::stepMenusInPlay(*menus, **game, {}, {}, errors); };
	const auto repels = [&] { return sim::bag::count((*game)->wild().bag, (*game)->itemPockets(), kRepel).value_or(0); };
	PT_CHECK(step(Action::Menu) && step(Action::Confirm) && menus->pockets() && step(Action::Confirm) &&
			 menus->itemMenu() && menus->itemMenu()->choices[2] == apps::ItemChoice::Trash);
	PT_CHECK(step(Action::Down) && step(Action::Down) && step(Action::Confirm) && menus->trash() &&
			 menus->trash()->most == kStack && menus->itemMenu());
	for (int i = 0; i < 1000 && menus->trash()->stage == apps::TrashStage::Opening; ++i) {
		(void)wait();
	}
	PT_CHECK(!menus->itemMenu());
	PT_CHECK(step(Action::Up) && step(Action::Confirm) && menus->trash()->count == kThrown);
	for (int i = 0; i < 1000 && menus->trash()->stage != apps::TrashStage::Choosing; ++i) {
		(void)wait();
	}
	PT_CHECK(step(Action::Confirm) && menus->trash()->stage == apps::TrashStage::Thrown);
	for (int i = 0; i < 1000 && repels() == kStack; ++i) {
		(void)wait();
	}
	PT_CHECK(repels() == kStack - kThrown && errors.empty());
	PT_CHECK(step(Action::Confirm) && !menus->trash() && menus->pockets());
}

// USE on a repel and the Escape Rope in play (field-menus.md, Repel and Escape Rope), on Route 201 (not a cave): the
// Repel plays the pick's sound and kRepelSound, works at once and leaves the bag when its message closes, without a
// sound; a second is refused while it works, with the pick's sound alone, and stays; the Escape Rope is refused, stays
// and its message closes without a sound.
void repelInPlay(const rom::Image &image) {
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	constexpr std::uint16_t kRepel = 79, kRepels = 3, kRopes = 2;
	options.bag[static_cast<std::size_t>(formats::Pocket::items)] = {{kRepel, kRepels}, {apps::Game::kEscapeRope, kRopes}};
	auto game = apps::Game::create(image, options);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(game && menus);
	if (!game || !menus) {
		return;
	}
	using input::Action;
	std::vector<std::string> errors;
	const auto step = [&](Action a) { return apps::stepMenusInPlay(*menus, **game, press(a), {}, errors); };
	const auto count = [&](std::uint16_t item) {
		return sim::bag::count((*game)->wild().bag, (*game)->itemPockets(), item).value_or(0);
	};
	PT_CHECK(step(Action::Menu) && step(Action::Confirm) && menus->pockets() && step(Action::Confirm) &&
			 menus->itemMenu() && menus->itemMenu()->choices[0] == apps::ItemChoice::Use);
	const std::vector<std::uint16_t> pick{apps::kPocketChoiceSound};
	PT_CHECK(step(Action::Confirm) &&
			 menus->sounds() == (std::vector<std::uint16_t>{apps::kPocketChoiceSound, apps::FieldMenus::kRepelSound}));
	PT_CHECK((*game)->repelWorks() && (*game)->wild().repel == 100 && count(kRepel) == kRepels && menus->pockets());
	PT_CHECK(step(Action::Confirm) && menus->sounds().empty() && count(kRepel) == kRepels - 1 && menus->pockets());
	PT_CHECK(step(Action::Confirm) && step(Action::Confirm) && menus->sounds() == pick && menus->pockets());
	PT_CHECK(step(Action::Confirm) && menus->sounds().empty() && count(kRepel) == kRepels - 1);
	PT_CHECK(step(Action::Down) && step(Action::Confirm) && menus->itemMenu() && step(Action::Confirm));
	PT_CHECK(menus->pockets() && count(apps::Game::kEscapeRope) == kRopes && !(*game)->state().partyUse);
	PT_CHECK(step(Action::Confirm) && menus->sounds().empty() && menus->pockets() && !menus->itemMenu() && errors.empty());
	const auto refusal = apps::Game::ropeRefusal(sim::UseCheck::NotHere);
	PT_CHECK(refusal && refusal->bank == 213 && refusal->index == 36);
	PT_CHECK(!apps::Game::ropeRefusal(sim::UseCheck::Allowed));
}

void namingInPlay(const rom::Image &image) {
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.party = {sim::battle::Battler{.species = 175, .level = 5, .hp = 20, .maxHp = 20}};
	options.scripts.naming = script::Naming{0};
	auto game = apps::Game::create(image, options);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(game && menus);
	if (!game || !menus) {
		return;
	}
	input::Actions confirm, menu;
	confirm.set(static_cast<std::size_t>(input::Action::Confirm));
	menu.set(static_cast<std::size_t>(input::Action::Menu));
	PT_CHECK(menus->step(**game, confirm) && menus->naming() && !menus->naming()->cursorShown);
	for (std::uint32_t f = 1; f < apps::kNamingKeysFrom; ++f) {
		PT_CHECK(menus->step(**game, f % 2 == 0 ? confirm : menu));
	}
	PT_CHECK(menus->naming() && !menus->naming()->cursorShown);
	PT_CHECK(menus->step(**game, confirm) && menus->naming()->cursorShown);
	PT_CHECK(menus->step(**game, menu) && menus->step(**game, confirm) && !menus->naming());
	for (std::uint32_t f = 1; f < apps::kNamingClosing; ++f) {
		PT_CHECK(menus->step(**game, {}));  // fading out over the field
	}
	PT_CHECK(!menus->step(**game, {}));

	auto art = apps::readNamingArt(tree);
	auto party = apps::readPartyArt(tree);
	auto icon = party ? apps::readPartyIcon(tree, *party, 175) : std::unexpected(party.error());
	PT_CHECK(art && party && icon);
	if (!art || !party || !icon) {
		return;
	}
	const apps::NamingScreen screen{.length = script::kNicknameLength, .emptyKeeps = true};
	const apps::NamingWindow window = apps::namingNameWindow(screen.length);
	const auto lit = [](const render::Picture &p, std::int64_t x0, std::int64_t x1, std::int64_t y0, std::int64_t y1) {
		std::size_t n = 0;
		for (std::int64_t y = y0; y < y1; ++y) {
			for (std::int64_t x = x0; x < x1; ++x) {
				const std::size_t i = static_cast<std::size_t>(y * 256 + x) * 4;
				n += p.rgba[i] != 0 || p.rgba[i + 1] != 0 || p.rgba[i + 2] != 0 ? 1u : 0u;
			}
		}
		return n;
	};
	const auto picture = [&](apps::NamingFadeOut levels, std::optional<bool> female) {
		return apps::namedMemberPicture(*art, *party, screen, {}, &*icon, female, levels);
	};
	const render::Picture shown = picture({}, false), plain = picture({}, std::nullopt);
	const std::int64_t right = window.x + window.width;
	PT_CHECK(lit(shown, window.x - 36, window.x - 2, 0, 32) > 40);         // the icon
	PT_CHECK(lit(shown, right, right + 16, 0, 32) > 4 && lit(plain, right, right + 16, 0, 32) == 0);  // the sign
	PT_CHECK(lit(picture({16, 16}, false), 0, 256, 0, 192) == 0);
	const render::Picture half = picture({16, 0}, false);
	PT_CHECK(lit(half, 0, 256, apps::kPromptTop, 192) == 0 && lit(half, 0, 256, 0, apps::kPromptTop) > 1000);
	std::printf("field_menu_test: 187's screen waits for keys, fades and shows the icon and the sign\n");
}

// GIVE's question (field-menus.md, Giving an item), against tools/harness/party_give.py: Turtwig holding a Repel is
// given a Super Repel; A on the printed first page plays kPageSound, and YES/NO opens 317, 161 and 44 frames after
// it at SLOW, MID and FAST (the game: 317, 162 and 43). YES gives; the answer then goes back on A, without a sound.
void giveTiming(const fs::Tree &tree) {
	auto pocketArt = apps::readPocketArt(tree);
	auto items = pocketArt ? apps::readItemMenuArt(tree, pocketArt->colors, pocketArt->font.glyphs.size())
						   : std::unexpected(pocketArt.error());
	auto art = items ? apps::readGiveArt(tree, pocketArt->font.glyphs.size()) : std::unexpected(items.error());
	PT_CHECK(art.has_value());
	if (!art) {
		return;
	}
	using input::Action;
	using Sounds = std::vector<std::uint16_t>;
	constexpr std::uint16_t kRepel = 79, kSuperRepel = 76;
	struct Speed {
		std::uint8_t each;
		int yesNo;
	};
	for (const Speed speed : {Speed{8, 317}, Speed{4, 161}, Speed{1, 44}}) {
		apps::Give g;
		g.item = kSuperRepel;
		PT_CHECK(!apps::pickForGive(g, *art, *items, 0, kRepel, false, {1, 2, 3}, speed.each) &&
				 g.stage == apps::GiveStage::Holding && g.sounds == Sounds{apps::kPocketChoiceSound});
		for (int i = 0; i < 1000 && !g.print.box.printed(); ++i) {
			(void)apps::stepGive(g, *art, *items, {}, speed.each);
		}
		PT_CHECK(!apps::stepGive(g, *art, *items, press(Action::Confirm), speed.each) && g.print.box.page == 1 &&
				 g.sounds == Sounds{apps::kPageSound});
		int frame = 1;
		while (g.stage == apps::GiveStage::Holding && frame < 1000) {
			(void)apps::stepGive(g, *art, *items, {}, speed.each);
			++frame;
		}
		PT_CHECK(frame == speed.yesNo);
		PT_CHECK(!apps::stepGive(g, *art, *items, press(Action::Down), speed.each) && g.cursor == 1);
		PT_CHECK(!apps::stepGive(g, *art, *items, press(Action::Up), speed.each) && g.cursor == 0);
		PT_CHECK(apps::stepGive(g, *art, *items, press(Action::Confirm), speed.each) == apps::GiveEnd::Given &&
				 g.stage == apps::GiveStage::Switched);
		for (int i = 0; i < 1000 && !g.print.box.printed(); ++i) {
			PT_CHECK(!apps::stepGive(g, *art, *items, press(Action::Confirm), speed.each));  // A waits for the end
		}
		for (int i = 0; i < speed.each; ++i) {
			(void)apps::stepGive(g, *art, *items, {}, speed.each);
		}
		PT_CHECK(apps::stepGive(g, *art, *items, press(Action::Confirm), speed.each) == apps::GiveEnd::Back &&
				 g.sounds.empty());
	}
}

// USE on medicine (field-menus.md, Medicine), against tools/harness/menu_medicine.py at MID, from the pick (frame 1):
// the item used on frame 3; a Potion on Turtwig at 3 of 23 HP plays kHealSound on 5, its HP shown rising a point then
// and every 2 frames to 23 on 43, its answer's letters from 45; a Full Restore at full HP on a poisoned Turtwig, the
// sound on 5 and the letters from 7; an Antidote, both on 6; a Potion at full HP, "no effect" from 3, nothing used.
// Once printed, A goes back, without a sound.
void medicineTiming(const fs::Tree &tree) {
	auto pocketArt = apps::readPocketArt(tree);
	auto items = pocketArt ? apps::readItemMenuArt(tree, pocketArt->colors, pocketArt->font.glyphs.size())
						   : std::unexpected(pocketArt.error());
	auto art = items ? apps::readMedicineArt(tree, pocketArt->font.glyphs.size()) : std::unexpected(items.error());
	PT_CHECK(art.has_value());
	if (!art) {
		return;
	}
	constexpr std::uint16_t kPotion = 17, kAntidote = 18, kFullRestore = 23, kMaxHp = 23;
	constexpr std::uint8_t kMid = 4;
	struct Case {
		std::uint16_t item, hp;
		std::uint32_t status;
		int sound, letters, used;  // frames, 0 for none
		std::uint16_t entry;
	};
	for (const Case c : {Case{kPotion, 3, 0, 5, 45, 3, apps::kRestoredEntry},
						 Case{kFullRestore, kMaxHp, sim::battle::kPoisoned, 5, 7, 3, apps::kHealthyEntry},
						 Case{kAntidote, kMaxHp, sim::battle::kPoisoned, 6, 6, 3, apps::kPoisonCuredEntry},
						 Case{kPotion, kMaxHp, 0, 0, 3, 0, apps::kNoEffectEntry}}) {
		sim::battle::Battler member;
		member.hp = c.hp;
		member.maxHp = kMaxHp;
		member.status = c.status;
		const formats::item::Item &record = items->records[c.item];
		apps::Medicine m;
		m.item = c.item;
		apps::pickForMedicine(m, *art, record, 0, member, sim::medicine::effect(member, record), {1, 2, 3}, kMid);
		PT_CHECK(m.sounds == std::vector<std::uint16_t>{apps::kPocketChoiceSound});
		int sound = 0, letters = 0, used = 0, full = 0;
		for (int frame = 2; frame < 200; ++frame) {
			if (apps::stepMedicine(m, *art, {}, kMid) == apps::MedicineEnd::Used) {
				used = frame;
			}
			if (m.sounds == std::vector<std::uint16_t>{apps::kHealSound}) {
				sound = frame;
			}
			if (letters == 0 && apps::bagLettersShown(m.print) > 0) {
				letters = frame;
			}
			if (full == 0 && apps::medicineHpShown(m) == kMaxHp) {
				full = frame;
			}
		}
		PT_CHECK(sound == c.sound && letters == c.letters && used == c.used && m.entry == c.entry);
		PT_CHECK(c.hp == kMaxHp || full == 43);
		PT_CHECK(apps::stepMedicine(m, *art, press(input::Action::Confirm), kMid) == apps::MedicineEnd::Back &&
				 m.sounds.empty());
	}
}

// GIVE in play (field-menus.md, Giving an item): B on the party screen goes back to the bag; a Repel to Turtwig
// holding nothing leaves the bag at the A; a Super Repel then asks to switch, and YES puts the Repel back.
void giveInPlay(const rom::Image &image) {
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	constexpr std::uint16_t kRepel = 79, kSuperRepel = 76, kStack = 15, kSupers = 5;
	options.bag[static_cast<std::size_t>(formats::Pocket::items)] = {{kRepel, kStack}, {kSuperRepel, kSupers}};
	options.party = {sim::battle::Battler{.species = 387, .level = 5, .hp = 20, .maxHp = 20}};
	auto game = apps::Game::create(image, options);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(game && menus);
	if (!game || !menus) {
		return;
	}
	using input::Action;
	std::vector<std::string> errors;
	const auto step = [&](Action a) { return apps::stepMenusInPlay(*menus, **game, press(a), {}, errors); };
	const auto wait = [&] { return apps::stepMenusInPlay(*menus, **game, {}, {}, errors); };
	const auto count = [&](std::uint16_t item) {
		return sim::bag::count((*game)->wild().bag, (*game)->itemPockets(), item).value_or(0);
	};
	const auto toGive = [&] {  // A on the item, Down to GIVE, A
		return step(Action::Confirm) && step(Action::Down) && step(Action::Confirm) && menus->give() &&
			   menus->party() == 0;
	};
	PT_CHECK(step(Action::Menu) && step(Action::Down) && step(Action::Confirm) && menus->pockets() && toGive());
	PT_CHECK(step(Action::Cancel) && !menus->give() && !menus->party() && menus->pockets() && !menus->itemMenu());
	PT_CHECK(toGive() && step(Action::Confirm) && menus->give() && menus->give()->stage == apps::GiveStage::Given);
	PT_CHECK(count(kRepel) == kStack - 1 && (*game)->wild().party[0].item == kRepel && errors.empty());
	for (int i = 0; i < 1000 && menus->give(); ++i) {
		(void)step(Action::Confirm);
	}
	PT_CHECK(!menus->give() && menus->pockets() && step(Action::Down) && toGive());
	PT_CHECK(step(Action::Confirm) && menus->give() && menus->give()->stage == apps::GiveStage::Holding);
	for (int i = 0; i < 1000 && menus->give() && menus->give()->stage == apps::GiveStage::Holding; ++i) {
		(void)step(Action::Confirm);
	}
	PT_CHECK(menus->give() && menus->give()->stage == apps::GiveStage::Switching && step(Action::Confirm));
	PT_CHECK(count(kRepel) == kStack && count(kSuperRepel) == kSupers - 1 &&
			 (*game)->wild().party[0].item == kSuperRepel && errors.empty());
	for (int i = 0; i < 1000 && menus->give(); ++i) {
		(void)wait();
		(void)step(Action::Confirm);
	}
	PT_CHECK(!menus->give() && menus->pockets());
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
	flyByMap(*image);
	hatchInPlay(*image, false);
	hatchInPlay(*image, true);
	fameInPlay(*image);
	dexInPlay(*image);
	cardInPlay(*image);
	optionsInPlay(*image);
	partyPickInPlay(*image);
	namingInPlay(*image);
	itemMenuInPlay(*image);
	giveTiming(fs::Tree(*image));
	medicineTiming(fs::Tree(*image));
	giveInPlay(*image);
	trashInPlay(*image);
	repelInPlay(*image);
}

}  // namespace

int main() {
	window();
	yesNo();
	scriptMenu();
	fieldMenu();
	fades();
	iconFrames();
	board();
	playersRom();
	return test::finish("field_menu_test");
}
