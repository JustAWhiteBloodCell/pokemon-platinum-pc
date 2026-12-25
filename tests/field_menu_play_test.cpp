// The field menus drawn in play beside the game's pictures, and the party's field moves.

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "field_menu.h"
#include "assets/battle_art.h"
#include "assets/zone_camera.h"
#include "sim/bag.h"
#include "sim/eggs.h"
#include "rom_fixture.h"


using namespace pt;
using test::failures;

namespace pt::field_menu_test {

namespace {

constexpr float kMapSide = 16 * 32 * 30, kAspect = 4.0f / 3;

render::Matrix viewAt(float x, float z) { return assets::fieldView({}, {x, x / 64, z}, kAspect); }

constexpr std::size_t kStack = 49;  // pictures one over the other, more than any screen of play has

// A stack at a place of the map, over a scene that is as near as can be, each picture a dot smaller all round and of
// its own colour: a row across the picture shows each of them once.
void stackDrawn(render::Renderer &renderer, const render::Matrix &view, const std::string &name) {
	constexpr std::uint8_t kLevels = 8, kLevel = 32, kMiddle = kLevel / 2;  // clear of the picture's 5 bits a colour
	const auto colorOf = [](std::size_t under) {
		return std::array<std::uint8_t, 4>{static_cast<std::uint8_t>(under % kLevels * kLevel + kMiddle),
										   static_cast<std::uint8_t>(under / kLevels * kLevel + kMiddle), render::kOpaque, render::kOpaque};
	};
	std::vector<render::Vertex> vertices;
	std::vector<std::uint32_t> indices;
	std::vector<render::Batch> batches;
	const auto add = [&](const std::optional<std::array<render::Vertex, 4>> &corners, std::array<std::uint8_t, 4> color) {
		PT_CHECK(corners.has_value());
		if (!corners) {
			return;
		}
		batches.push_back({static_cast<std::uint32_t>(indices.size()), static_cast<std::uint32_t>(apps::kQuadCorners.size()),
						   {nullptr, render::Blend::Mix}});
		for (const std::uint32_t k : apps::kQuadCorners) {
			indices.push_back(static_cast<std::uint32_t>(vertices.size()) + k);
		}
		for (render::Vertex v : *corners) {
			v.color = color;
			vertices.push_back(v);
		}
	};
	constexpr float kNearest = 1.0f / 1024;  // nearer than the pictures
	add(apps::cornersAt(view, {0, 0}, {256, 192}, kNearest), {0, 0, 0, render::kOpaque});
	for (std::size_t under = 0; under < kStack; ++under) {
		const auto in = static_cast<float>(under);
		add(apps::overlayCorners(view, {in, in}, {256 - 2 * in, 192 - 2 * in}), colorOf(under));
	}
	PT_CHECK(batches.size() == kStack + 1);
	const std::span<const render::Batch> all(batches);
	render::Scene scene{vertices, indices, {all.first(1), view}, {}};
	scene.main.over = all.subspan(1);
	const auto drawn = renderer.render(scene);
	PT_CHECK(drawn.has_value());
	if (!drawn) {
		return;
	}
	constexpr std::size_t kRow = 96;
	std::size_t hidden = 0;
	for (std::size_t under = 0; under < kStack; ++under) {
		const std::size_t at = (kRow * drawn->extent.width + under) * render::kRgbaBytes;
		const auto color = colorOf(under);
		hidden += drawn->rgba[at] / kLevel != color[0] / kLevel || drawn->rgba[at + 1] / kLevel != color[1] / kLevel;
	}
	PT_CHECK(hidden == 0);
	if (hidden != 0) {
		std::printf("%s: %zu of %zu pictures are not where they lie\n", name.c_str(), hidden, kStack);
	}
}

}  // namespace

// Pictures over the field lie in the order they are drawn in at every place of the map, over whatever the scene has near,
// and no corner is cut by the near plane, though the corners go through the field's view and back in floats.
void overlaysInOrder() {
	constexpr std::array<std::array<float, 2>, 3> kSizes{{{256, 192}, {112, 64}, {8, 8}}};
	constexpr float kPlaces = 97;
	std::size_t wrong = 0;
	for (float at = 0; at < kMapSide; at += kPlaces) {
		const render::Matrix view = viewAt(at, kMapSide - at);
		for (const auto &size : kSizes) {
			const auto corners = apps::overlayCorners(view, {256 - size[0], 192 - size[1]}, size);
			if (!corners) {
				++wrong;
				continue;
			}
			for (const render::Vertex &v : *corners) {
				const auto &[x, y, z] = v.position;
				const float depth = (view[2] * x + view[6] * y + view[10] * z + view[14]) / (view[3] * x + view[7] * y + view[11] * z + view[15]);
				wrong += depth <= 0 || depth >= 1;
			}
		}
	}
	PT_CHECK(wrong == 0);

	for (const auto api : {render::Api::Vulkan, render::Api::OpenGl}) {
		auto device = render::Device::create({.api = api, .software = true});
		auto renderer = device ? render::Renderer::create(**device, render::Settings::accurate())
							   : std::unexpected(render::Error{"no device"});
		PT_CHECK(renderer.has_value());
		if (!renderer) {
			continue;
		}
		constexpr float kEdge = 8;
		const std::array<std::array<float, 2>, 5> places{
			{{kEdge, kEdge}, {kMapSide, kEdge}, {kEdge, kMapSide}, {kMapSide, kMapSide}, {115 * 16 + kEdge, 854 * 16 + kEdge}}};
		for (const auto &[x, z] : places) {
			stackDrawn(*renderer, viewAt(x, z), std::string(render::nameOf(api)) + " at " + std::to_string(x) + ", " + std::to_string(z));
		}
	}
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
	scripts.board = script::Board{.style = 0, .picture = 0, .up = true};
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

	// 742's list of moves 291 and 189 and its quit, then 748's window of 291's costs (tools/harness/menu_tutor.py).
	{
		auto movesFile = banks->member(script::moveNameBank);
		auto moves = movesFile ? formats::readBank(*movesFile, font->glyphs.size()) : std::unexpected(movesFile.error());
		PT_CHECK(moves && moves->size() > 291);
		script::ScriptState tutor;
		tutor.menu = script::Menu{.x = 20, .y = 1, .bank = apps::kYesNoBank,
								  .options = {{291, 291}, {189, 189}, {5, script::kMenuCancelled}}, .shown = true,
								  .list = true, .moveNames = true};
		tutor.tutorCosts = script::ScriptState::TutorCosts{21, 1, 291, {2, 4, 2, 0}};
		auto tutorOverlays = menus->overlays(*renderer, tutor, {});
		PT_CHECK(tutorOverlays && tutorOverlays->size() == 2 && (*tutorOverlays)[0].at == (std::array<float, 2>{152, 0}) &&
				 (*tutorOverlays)[1].at == (std::array<float, 2>{160, 0}));
		if (moves && moves->size() > 291 && tutorOverlays && tutorOverlays->size() == 2) {
			const render::Picture list = apps::scriptMenuPicture(
				*art, *font, {apps::characters((*moves)[291]), apps::characters((*moves)[189]), words(5)},
				{.list = true, .wide = apps::kTutorListColumns});
			auto costs = apps::tutorCostsPicture(*art, *font, *bank, {2, 4, 2, 0});
			const std::vector<apps::PlayDrawing::Overlay> listAlone{(*tutorOverlays)[0]}, costsAlone{(*tutorOverlays)[1]};
			// One scene at a time: a scene's overlays are the drawing's until the next.
			auto listScene = (*drawing)->at((*game)->state(), 4.0f / 3, {}, listAlone);
			auto listDrawn = listScene ? renderer->render(*listScene) : std::unexpected(render::Error{listScene.error().message});
			auto costsScene = (*drawing)->at((*game)->state(), 4.0f / 3, {}, costsAlone);
			auto costsDrawn = costsScene ? renderer->render(*costsScene) : std::unexpected(render::Error{costsScene.error().message});
			PT_CHECK(list.extent.width == (apps::kTutorListColumns + 2) * 8 && costs);
			PT_CHECK(listDrawn && differing(*listDrawn, list, {152, 0}) == 0);
			PT_CHECK(costs && costsDrawn && differing(*costsDrawn, *costs, {160, 0}) == 0);
			std::printf("field_menu_test: 742's list and 748's window drawn in play, %zu and %zu pixels differ\n",
						listDrawn ? differing(*listDrawn, list, {152, 0}) : 0,
						costs && costsDrawn ? differing(*costsDrawn, *costs, {160, 0}) : 0);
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
	// With its icons and the highlight: as the game does, the cursor shows where it was for kFieldMenuShownFrom
	// frames, Pokémon's icon still rocking (field-menus.md, Field menu).
	auto sprites = apps::readFieldMenuSprites(tree);
	PT_CHECK(sprites && withName->menu()->moved && withName->menu()->chosenFrames == 0);
	if (!sprites) {
		return;
	}
	const auto wasShown = apps::fieldMenuShown(*sprites, *withName->menu());
	const auto rocking = apps::fieldMenuPose(*sprites, apps::FieldEntry::Pokemon, false, withName->menu()->lastFrames);
	PT_CHECK(wasShown && wasShown->cursor == 0 && wasShown->pose == rocking);
	const render::Picture menu =
		apps::fieldMenuPicture(*list, *font, rows, 0, &*sprites, withName->menu()->entries, rocking);
	PT_CHECK(drawn && differing(*drawn, menu, {152, 0}) == 0);
	// Then Bag's icon at its growing's frame kFieldMenuShownFrom.
	apps::FieldMenu later = *withName->menu();
	later.chosenFrames = apps::kFieldMenuShownFrom;
	PT_CHECK((apps::fieldMenuShown(*sprites, later) ==
			  apps::FieldMenuShown{1, apps::fieldMenuPose(*sprites, apps::FieldEntry::Bag, true, apps::kFieldMenuShownFrom)}));
	// Just opened, the menu is not shown at all.
	apps::FieldMenu opened = later;
	opened.moved = false;
	opened.chosenFrames = apps::kFieldMenuShownFrom - 1;
	PT_CHECK(!apps::fieldMenuShown(*sprites, opened));
	// Six frames on, grown a tenth, then rocking once grown: drawn anew.
	constexpr std::int32_t kGrown = 4506;
	PT_CHECK(apps::fieldMenuPose(*sprites, apps::FieldEntry::Bag, true, 2).scale == kGrown);
	PT_CHECK(apps::fieldMenuPose(*sprites, apps::FieldEntry::Bag, true, 26) == (apps::FieldMenuPose{728, 4096}));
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
	// The engine's hint for the controls screen, and item asking for it once (controls.md).
	PT_CHECK(withName->optionsScreen()->hint.empty() && !withName->takeControlsAsked());
	withName->setControlsHint("Y Controls");
	PT_CHECK(withName->optionsScreen()->hint.size() == 10);
	PT_CHECK(withName->step(**game, press(Action::Item)) && withName->optionsScreen() && withName->takeControlsAsked() &&
			 !withName->takeControlsAsked());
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

// The party screen's member menu on Route 201 (field-movement.md, From the party menu): a member's Flash, Fly and
// Teleport; Teleport picked, the check allows it, the menus close and the warp to home's outside tile comes on frame
// 405.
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
	using apps::MemberItem;
	const std::vector<apps::MemberRow> rows{{MemberItem::Move, sim::PartyUse::Flash, 148},
											{MemberItem::Move, sim::PartyUse::Fly, 19},
											{MemberItem::Move, sim::PartyUse::Teleport, 100},
											{MemberItem::Switch},
											{MemberItem::Item},
											{MemberItem::Cancel}};
	PT_CHECK(menus->memberMenu()->rows == rows);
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

// USE on a TM or HM in play (field-menus.md, TMs and HMs): the bag's two messages and YES, then the party screen. A
// member that cannot learn the move gets the refusal and nothing changes; one that can learns it into its first free
// slot with its base PP, its friendship up by 1; the HM stays in the bag and the TM is used up.
void teachInPlay(const rom::Image &image) {
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	constexpr std::uint16_t kHm06 = 425, kTm10 = 337, kRockSmash = 249, kHiddenPower = 237, kTackle = 33;
	constexpr std::uint16_t kBidoof = 399, kStarly = 396;
	constexpr std::uint8_t kRockSmashPp = 15, kHiddenPowerPp = 15, kFriendship = 70;
	options.bag[static_cast<std::size_t>(formats::Pocket::machines)] = {{kTm10, 1}, {kHm06, 1}};
	const sim::battle::Battler bidoof{.species = kBidoof, .level = 5, .hp = 20, .maxHp = 20, .moves = {kTackle},
									  .pp = {35}, .friendship = kFriendship};
	sim::battle::Battler starly = bidoof;
	starly.species = kStarly;
	options.party = {bidoof, starly};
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
	const auto toParty = [&] {  // A on the machine and on USE, then through the messages to YES
		if (!step(Action::Confirm) || !step(Action::Confirm) || !menus->teach()) {
			return false;
		}
		for (int i = 0; i < 1000 && menus->teach() && menus->teach()->stage != apps::TeachStage::Choosing; ++i) {
			(void)wait();
			(void)step(Action::Confirm);
		}
		return menus->teach() && menus->teach()->stage == apps::TeachStage::Choosing && menus->party() == 0;
	};
	const auto back = [&] {  // A until the answer closes
		for (int i = 0; i < 1000 && menus->teach(); ++i) {
			(void)wait();
			(void)step(Action::Confirm);
		}
		return !menus->teach() && menus->pockets();
	};
	PT_CHECK(step(Action::Menu) && step(Action::Down) && step(Action::Confirm) && menus->pockets());
	for (int i = 0; i < 8 && menus->pockets()->at.pocket != static_cast<std::uint8_t>(formats::Pocket::machines); ++i) {
		(void)step(Action::Right);
	}
	PT_CHECK(menus->pockets()->at.pocket == static_cast<std::uint8_t>(formats::Pocket::machines));
	PT_CHECK(step(Action::Down) && toParty() && menus->teach()->move == kRockSmash && menus->teach()->hidden);
	PT_CHECK(step(Action::Down) && step(Action::Confirm) && menus->teach()->answer == apps::kNotCompatibleEntry);
	PT_CHECK(back() && (*game)->wild().party[1].moves[1] == 0 && count(kHm06) == 1 && errors.empty());
	PT_CHECK(toParty() && step(Action::Confirm) && menus->teach()->answer == apps::kLearnedEntry);
	const sim::battle::Battler &taught = (*game)->wild().party[0];
	PT_CHECK(taught.moves[1] == kRockSmash && taught.pp[1] == kRockSmashPp && taught.friendship == kFriendship + 1);
	PT_CHECK(back() && count(kHm06) == 1 && errors.empty());
	PT_CHECK(step(Action::Up) && toParty() && !menus->teach()->hidden && step(Action::Down) && step(Action::Confirm));
	PT_CHECK((*game)->wild().party[1].moves[1] == kHiddenPower && (*game)->wild().party[1].pp[1] == kHiddenPowerPp);
	PT_CHECK(back() && count(kTm10) == 0 && errors.empty());
	for (const std::string &e : errors) {
		std::fprintf(stderr, "teachInPlay: %s\n", e.c_str());
	}
}

// The same by mouse (controls.md, Party, bag, Pokédex, boxes, the trainer card): a click on the machines pocket's icon,
// two on HM06's row (the cursor, then A), one on USE, clicks through the messages and YES, one on Bidoof's panel; it
// learns Rock Smash, and clicks go on to the bag.
void teachByMouse(const rom::Image &image) {
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	constexpr std::uint16_t kHm06 = 425, kTm10 = 337, kRockSmash = 249, kTackle = 33, kBidoof = 399;
	options.bag[static_cast<std::size_t>(formats::Pocket::machines)] = {{kTm10, 1}, {kHm06, 1}};
	options.party = {sim::battle::Battler{.species = kBidoof, .level = 5, .hp = 20, .maxHp = 20, .moves = {kTackle},
										  .pp = {35}}};
	auto game = apps::Game::create(image, options);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(game && menus);
	if (!game || !menus) {
		return;
	}
	using input::Action;
	std::vector<std::string> errors;
	const auto click = [&](int x, int y) {
		const input::Pointer p{std::array<float, 2>{(static_cast<float>(x) + 0.5f) / 256.0f,
													(static_cast<float>(y) + 0.5f) / 192.0f},
							   true, true, true};
		return apps::stepMenusInPlay(*menus, **game, {}, {}, errors, p);
	};
	PT_CHECK(apps::stepMenusInPlay(*menus, **game, press(Action::Menu), {}, errors) &&
			 apps::stepMenusInPlay(*menus, **game, press(Action::Down), {}, errors) &&
			 apps::stepMenusInPlay(*menus, **game, press(Action::Confirm), {}, errors) && menus->pockets());
	const int pocket = static_cast<int>(formats::Pocket::machines);
	PT_CHECK(click(7 + 11 * pocket + 5, 96) && menus->pockets()->at.pocket == pocket);
	PT_CHECK(click(150, 2 * 16 + 8) && click(150, 2 * 16 + 8) && menus->itemMenu());
	const auto rows = static_cast<int>(menus->itemMenu()->choices.size());
	PT_CHECK(click(200, (23 - 2 * rows) * 8 + 4) && menus->teach());
	for (int i = 0; i < 1000 && menus->teach() && menus->teach()->stage != apps::TeachStage::Choosing; ++i) {
		(void)click(200, 96 + 8 + 4);  // through the messages, and YES
	}
	PT_CHECK(menus->teach() && menus->teach()->stage == apps::TeachStage::Choosing);
	PT_CHECK(click(40, 20) && (*game)->wild().party[0].moves[1] == kRockSmash);
	for (int i = 0; i < 1000 && menus->teach(); ++i) {
		(void)click(40, 20);
	}
	PT_CHECK(!menus->teach() && menus->pockets() && errors.empty());
}

// The forget step (field-menus.md, TMs and HMs): Turtwig knows four moves, Rock Smash among them. NO and NO again ask
// once more; in the list an HM's move is refused, the new move asks to stop, and YES there leaves all as it was. A
// known move picked is replaced by the TM's, which is used up.
void forgetInPlay(const rom::Image &image) {
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	constexpr std::uint16_t kTm10 = 337, kHiddenPower = 237, kTackle = 33, kWithdraw = 110, kAbsorb = 71;
	constexpr std::uint16_t kRockSmash = 249, kTurtwig = 387, kTms = 2;
	constexpr std::uint8_t kHiddenPowerPp = 15, kWithdrawRow = 1, kRockSmashRow = 3;
	options.bag[static_cast<std::size_t>(formats::Pocket::machines)] = {{kTm10, kTms}};
	options.party = {sim::battle::Battler{.species = kTurtwig, .level = 15, .hp = 40, .maxHp = 40,
										  .moves = {kTackle, kWithdraw, kAbsorb, kRockSmash}, .pp = {35, 40, 25, 15}}};
	auto game = apps::Game::create(image, options);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(game && menus);
	if (!game || !menus) {
		return;
	}
	using input::Action;
	using apps::TeachStage;
	std::vector<std::string> errors;
	const auto step = [&](Action a) { return apps::stepMenusInPlay(*menus, **game, press(a), {}, errors); };
	const auto wait = [&] { return apps::stepMenusInPlay(*menus, **game, {}, {}, errors); };
	const auto teach = [&] { return menus->teach(); };
	const auto count = [&] { return sim::bag::count((*game)->wild().bag, (*game)->itemPockets(), kTm10).value_or(0); };
	const auto press = [&](TeachStage until) {  // waits and A until the stage, or until YES/NO opens
		for (int i = 0; i < 1000 && teach() && teach()->stage != until && !teach()->asking; ++i) {
			(void)wait();
			if (teach() && teach()->stage != until && !teach()->asking) {
				(void)step(Action::Confirm);
			}
		}
		return teach() && (teach()->stage == until || teach()->asking);
	};
	const auto no = [&] { return step(Action::Down) && step(Action::Confirm); };
	PT_CHECK(step(Action::Menu) && step(Action::Down) && step(Action::Confirm) && menus->pockets());
	for (int i = 0; i < 8 && menus->pockets()->at.pocket != static_cast<std::uint8_t>(formats::Pocket::machines); ++i) {
		(void)step(Action::Right);
	}
	PT_CHECK(step(Action::Confirm) && step(Action::Confirm) && press(TeachStage::Choosing) && step(Action::Confirm));
	PT_CHECK(teach() && teach()->stage == TeachStage::Forget && press(TeachStage::Picking) && no());
	PT_CHECK(teach()->stage == TeachStage::Stop && press(TeachStage::Picking) && no());
	PT_CHECK(teach()->stage == TeachStage::Forget && press(TeachStage::Picking) && step(Action::Confirm));
	PT_CHECK(teach()->stage == TeachStage::Picking);
	for (int i = 0; i < kRockSmashRow; ++i) {
		(void)step(Action::Down);
	}
	PT_CHECK(step(Action::Confirm) && teach()->hmKept && teach()->stage == TeachStage::Picking);
	PT_CHECK(step(Action::Confirm) && !teach()->hmKept && step(Action::Down) && step(Action::Confirm));
	PT_CHECK(teach()->stage == TeachStage::Stop && press(TeachStage::Answer) && step(Action::Confirm));
	PT_CHECK(teach() && teach()->answer == apps::kNotLearnedEntry && (*game)->wild().party[0].moves[1] == kWithdraw);
	for (int i = 0; i < 1000 && teach(); ++i) {
		(void)wait();
		(void)step(Action::Confirm);
	}
	PT_CHECK(!teach() && count() == kTms && errors.empty());
	PT_CHECK(step(Action::Confirm) && step(Action::Confirm) && press(TeachStage::Choosing) && step(Action::Confirm));
	PT_CHECK(press(TeachStage::Picking) && step(Action::Confirm) && teach()->stage == TeachStage::Picking);
	PT_CHECK(step(Action::Down) && teach()->row == kWithdrawRow && step(Action::Confirm));
	PT_CHECK(teach()->stage == TeachStage::Forgot && press(TeachStage::Answer));
	const sim::battle::Battler &b = (*game)->wild().party[0];
	PT_CHECK(b.moves[kWithdrawRow] == kHiddenPower && b.pp[kWithdrawRow] == kHiddenPowerPp && count() == kTms - 1);
	PT_CHECK(b.moves[kRockSmashRow] == kRockSmash && errors.empty());
	for (const std::string &e : errors) {
		std::fprintf(stderr, "forgetInPlay: %s\n", e.c_str());
	}
}

}  // namespace pt::field_menu_test
