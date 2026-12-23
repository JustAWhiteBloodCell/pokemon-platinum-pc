// The screens the field opens in play: the egg's hatch, the Hall of Fame and the credits, the town map's fly, the
// Pokédex, the trainer card and the options.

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
	// The save's screen follows, its sound once, then the credits (field-menus.md, The game clear's save).
	PT_CHECK(menus->clearSave().has_value());
	std::ptrdiff_t saved = 0;
	for (int frames = 0; frames < 1000 && menus->clearSave(); ++frames) {
		PT_CHECK(apps::stepMenusInPlay(*menus, **game, {}, {}, errors));
		saved += std::ranges::count(menus->sounds(), apps::kClearSavedSound);
	}
	PT_CHECK(!menus->clearSave() && saved == 1 && errors.empty());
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

// Fly from the member menu on Route 201 with every badge and Twinleaf open (town-map.md): the map opens on the
// player's block, B brings the party screen back, and down then A on Twinleaf lands there on frame 346.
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

// 170's Town Map to look at (town-map.md, In play): it opens over the field as the script asks, A on a town does
// nothing, and B's way out closes the script's screen when the cover is gone.
void townMapView(const rom::Image &image) {
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	PT_CHECK(script::setFlag(options.scripts, sim::firstTownFlag, true).has_value());  // Twinleaf open
	options.scripts.screen = script::Screen::TownMapView;
	auto game = apps::Game::create(image, options);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(game && menus);
	if (!game || !menus) {
		return;
	}
	std::vector<std::string> errors;
	const auto press = [&](std::optional<input::Action> a, const input::Actions &held = {}) {
		input::Actions pressed;
		if (a) {
			pressed.set(static_cast<std::size_t>(*a));
		}
		return apps::stepMenusInPlay(*menus, **game, pressed, held, errors);
	};
	using input::Action;
	PT_CHECK((*game)->step({}).has_value() && (*game)->scripts().screen == script::Screen::TownMapView);  // served
	PT_CHECK(press(std::nullopt) && menus->townMap() && !menus->party() && !menus->menu());
	for (std::uint16_t age = 2; age < apps::kMapInput; ++age) {
		PT_CHECK(press(std::nullopt));
	}
	input::Actions down;
	down.set(static_cast<std::size_t>(Action::Down));
	PT_CHECK(press(std::nullopt, down));
	for (int f = 0; f < 10; ++f) {
		PT_CHECK(press(std::nullopt));
	}
	PT_CHECK(menus->townMap() && menus->townMap()->selected == 0u);
	PT_CHECK(press(Action::Confirm) && menus->townMap() && menus->townMap()->ending == apps::TownMapEnd::None);
	PT_CHECK(!menus->takeFly() && (*game)->scripts().screen == script::Screen::TownMapView);
	PT_CHECK(press(Action::Cancel) && menus->townMap()->ending == apps::TownMapEnd::Closed);
	for (int f = 0; f < 200 && menus->townMap(); ++f) {
		PT_CHECK((*game)->scripts().screen == script::Screen::TownMapView);
		(void)press(std::nullopt);
	}
	PT_CHECK(!menus->townMap() && !(*game)->scripts().screen && errors.empty());
	PT_CHECK(!press(std::nullopt) && !menus->townMap());  // the field has the frame again
	std::printf("field_menu_test: 170's Town Map opens over the field and B closes its screen\n");
}

// 376's bag (pocket-screen.md, Picking for a script): it opens over the field on the Items pocket alone; a Potion is
// refused with a message and the bag stays, Left does not change the pocket, Confirm on a Damp Mulch closes the
// script's screen with it; on the Berries pocket B closes it with 0.
void bagPick(const rom::Image &image) {
	const fs::Tree tree(image);
	for (const bool berries : {false, true}) {
		apps::PlayOptions options;
		options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
		options.zone = 342;
		options.at = std::array<std::int32_t, 2>{115, 854};
		constexpr std::uint16_t kPotion = 17, kDampMulch = 96, kPecha = 151;
		options.bag[static_cast<std::size_t>(formats::Pocket::items)] = {{kPotion, 2}, {kDampMulch, 2}};
		options.bag[static_cast<std::size_t>(formats::Pocket::berries)] = {{kPecha, 3}};
		options.scripts.screen = berries ? script::Screen::BerryBag : script::Screen::MulchBag;
		options.scripts.screenWords[0] = 0x1234;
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
		PT_CHECK((*game)->step({}).has_value() && (*game)->scripts().screen);  // served
		PT_CHECK(press(std::nullopt) && menus->pockets() && menus->pockets()->onePocket);
		PT_CHECK(menus->pockets() && menus->pockets()->at.pocket == (berries ? 4 : 0));
		PT_CHECK(press(Action::Left) && menus->pockets() && menus->pockets()->at.pocket == (berries ? 4 : 0));
		if (berries) {
			PT_CHECK(press(Action::Cancel) && !menus->pockets());
			PT_CHECK(!(*game)->scripts().screen && (*game)->scripts().screenWords[0] == 0);
		} else {
			PT_CHECK(press(Action::Confirm) && menus->pockets() && (*game)->scripts().screen);  // the Potion: not now
			PT_CHECK(press(Action::Confirm) && menus->pockets());  // the message closes
			PT_CHECK(press(Action::Down) && press(Action::Confirm) && !menus->pockets());
			PT_CHECK(!(*game)->scripts().screen && (*game)->scripts().screenWords[0] == kDampMulch);
		}
		PT_CHECK(errors.empty() && !press(std::nullopt) && !menus->pockets());  // the field has the frame again
	}
	std::printf("field_menu_test: 376's bag opens on one pocket and gives the script its pick\n");
}

// 541's group name in play (field-menus.md, The group name): the naming screen opens; OK with nothing typed closes it
// and keeps record 0; a letter typed then OK makes it record 0's group name.
void groupName(const rom::Image &image) {
	const fs::Tree tree(image);
	for (const bool typed : {false, true}) {
		apps::PlayOptions options;
		options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
		options.zone = 342;
		options.at = std::array<std::int32_t, 2>{115, 854};
		options.scripts.screen = script::Screen::GroupName;
		options.scripts.screenVariable = 0x8004;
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
		PT_CHECK((*game)->step({}).has_value() && (*game)->scripts().screen);  // served
		PT_CHECK(press(std::nullopt) && menus->naming() && menus->naming()->name.empty());
		for (std::uint32_t f = 0; f < apps::kNamingKeysFrom; ++f) {
			press(std::nullopt);
		}
		std::uint16_t letter = 0;
		PT_CHECK(press(Action::Confirm) && menus->naming() && menus->naming()->cursorShown);  // the first press
		if (typed) {
			PT_CHECK(press(Action::Confirm) && menus->naming());  // types the first key
			letter = menus->naming() && menus->naming()->name.size() == 1 ? menus->naming()->name[0] : 0;
			PT_CHECK(letter != 0);
		}
		PT_CHECK(press(Action::Menu) && press(Action::Confirm) && !menus->naming());
		PT_CHECK(!(*game)->scripts().screen && (*game)->scripts().groups);
		if ((*game)->scripts().groups) {
			const auto &group = (*(*game)->scripts().groups)[0].group;
			PT_CHECK(typed ? group[0] == letter && group[1] == script::kGroupNameEnd : group[0] == script::kGroupNameEnd);
		}
		PT_CHECK(errors.empty());
	}
	std::printf("field_menu_test: 541's group name is named on the naming screen\n");
}

// 517's Geonet in play (field-menus.md, Geonet): with no place saved, the greeting, then the menu; REGISTER, YES,
// the first country and YES register it and open the globe; B there closes the screen and the script's record has
// the place, marked 3. Opened again, it goes straight to the globe.
void geonet(const rom::Image &image) {
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.scripts.screen = script::Screen::Geonet;
	auto game = apps::Game::create(image, options);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(game && menus);
	if (!game || !menus) {
		return;
	}
	std::vector<std::string> errors;
	using input::Action;
	const auto press = [&](std::optional<Action> a) {
		input::Actions pressed;
		if (a) {
			pressed.set(static_cast<std::size_t>(*a));
		}
		return apps::stepMenusInPlay(*menus, **game, pressed, {}, errors);
	};
	PT_CHECK((*game)->step({}).has_value() && (*game)->scripts().screen);  // served
	PT_CHECK(press(std::nullopt) && menus->geonet());
	std::vector<apps::GeonetPhase> seen;
	bool down = false;
	for (int frame = 0; frame < 4000 && menus->geonet(); ++frame) {
		const apps::GeonetPhase phase = menus->geonet()->phase();
		if (seen.empty() || seen.back() != phase) {
			seen.push_back(phase);
		}
		std::optional<Action> key;
		if (frame % 2 == 0) {
			// Every other frame, so a press is fresh.
		} else if (phase == apps::GeonetPhase::Menu && !down) {
			key = Action::Down;
			down = true;
		} else {
			key = phase == apps::GeonetPhase::Globe ? Action::Cancel : Action::Confirm;
		}
		press(key);
	}
	using P = apps::GeonetPhase;
	PT_CHECK(!menus->geonet() && !(*game)->scripts().screen);
	PT_CHECK((seen == std::vector<P>{P::Printing, P::Menu, P::Printing, P::YesNo, P::Printing, P::Countries,
									 P::Printing, P::YesNo, P::Globe}));
	const auto &record = (*game)->scripts().geonet;
	PT_CHECK(record && record->country == 1 && record->region == 0 && (record->marks[0] & 3) == 3);
	PT_CHECK(script::load(script::save((*game)->scripts())) == (*game)->scripts());
	const formats::Save saved = (*game)->liveSave();
	PT_CHECK(saved.geonet[formats::geonetCountryAt] == 1 && (saved.geonet[formats::geonetMarksAt] & 3) == 3);
	PT_CHECK(errors.empty());
	std::printf("field_menu_test: 517's Geonet registers a place and closes from the globe\n");
}

// 278's contest record in play (field-menus.md, The contest record): drawn over the field until A closes it and the
// script's screen; its numbers are the counts given, at most four digits each.
void contestRecord(const rom::Image &image) {
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.scripts.screen = script::Screen::ContestRecord;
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
	PT_CHECK((*game)->step({}).has_value() && (*game)->scripts().screen);  // served
	PT_CHECK(press(std::nullopt) && menus->contestRecordOpen());
	PT_CHECK(press(input::Action::Up) && menus->contestRecordOpen());
	PT_CHECK(press(input::Action::Confirm) && !menus->contestRecordOpen() && !(*game)->scripts().screen);
	PT_CHECK(errors.empty() && !press(std::nullopt));
	// The picture: a count changes only its own cell; past 9999 it shows 9999.
	auto menu = apps::readMenuArt(tree);
	auto textArt = apps::readMessageArt(tree);
	auto naming = apps::readNamingArt(tree);
	auto file = tree.member(apps::kBankArchive, apps::kRecordBank);
	auto bank = file && naming ? formats::readBank(*file, naming->font.glyphs.size()) : std::unexpected(rom::Error{});
	PT_CHECK(menu && textArt && naming && bank);
	if (menu && textArt && naming && bank) {
		apps::ContestRecordCounts counts{};
		const auto zero = apps::contestRecordPicture(*menu, *textArt, naming->font, *bank, {}, counts);
		counts[19] = 60000;
		const auto most = apps::contestRecordPicture(*menu, *textArt, naming->font, *bank, {}, counts);
		counts[19] = apps::kRecordMost;
		PT_CHECK(zero.extent.width == (apps::kRecordColumns + 2) * 8 && zero.rgba != most.rgba);
		PT_CHECK(apps::contestRecordPicture(*menu, *textArt, naming->font, *bank, {}, counts).rgba == most.rgba);
	}
	std::printf("field_menu_test: 278's contest record shows over the field until A\n");
}

// 763's Spear Pillar scene in play (field-menus.md, The Spear Pillar scene): it covers the field, darkening it over
// kFieldDark frames; bank 234's two messages start at kFirstMessage, printing in the box and waiting for Confirm at
// each page; kAfterMessage frames after the last key the scene runs kRunning frames and closes the script's screen.
void legendScene(const rom::Image &image) {
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	options.scripts.screen = script::Screen::Legend;
	auto game = apps::Game::create(image, options);
	auto menus = apps::FieldMenus::create(tree);
	auto textArt = apps::readMessageArt(tree);
	auto naming = apps::readNamingArt(tree);
	PT_CHECK(game && menus && textArt && naming);
	if (!game || !menus || !textArt || !naming) {
		return;
	}
	std::vector<std::string> errors;
	const auto frame = [&](std::optional<input::Action> a, bool hold = false) {
		input::Actions pressed, held;
		if (a) {
			pressed.set(static_cast<std::size_t>(*a));
			held.set(static_cast<std::size_t>(*a));
		}
		return apps::stepMenusInPlay(*menus, **game, hold ? input::Actions{} : pressed, held, errors);
	};
	const auto picture = [&] { return apps::legendPicture(*menus->legend(), naming->font, *textArt); };
	const auto alphaAt = [](const render::Picture &p, std::size_t x, std::size_t y) {
		return p.rgba[(y * p.extent.width + x) * render::kRgbaBytes + render::kAlpha];
	};
	PT_CHECK((*game)->step({}).has_value() && (*game)->scripts().screen);  // served
	PT_CHECK(frame(std::nullopt) && menus->legend() && menus->legend()->phase() == apps::LegendPhase::Opening);
	PT_CHECK(alphaAt(picture(), 0, 0) < render::kOpaque);  // the field shows through as it darkens
	PT_CHECK(menus->legend()->sceneDarkness() == apps::kLegendBlack);
	while (menus->legend() && menus->legend()->frame() + 1 < apps::kFirstMessage) {
		PT_CHECK(frame(input::Action::Confirm));  // keys do nothing before the messages
	}
	PT_CHECK(menus->legend()->phase() == apps::LegendPhase::Opening && alphaAt(picture(), 0, 0) == render::kOpaque &&
			 menus->legend()->sceneDarkness() == 0);
	PT_CHECK(frame(std::nullopt) && menus->legend()->phase() == apps::LegendPhase::Messages);
	std::size_t keys = 0;
	while (menus->legend() && menus->legend()->phase() == apps::LegendPhase::Messages && keys < 20) {
		if (!menus->legend()->box().printed()) {
			PT_CHECK(frame(input::Action::Confirm, true));
			continue;
		}
		if (!menus->legend()->waiting()) {
			PT_CHECK(frame(std::nullopt));
			continue;
		}
		const render::Picture shown = picture();
		PT_CHECK(alphaAt(shown, 0, 0) == render::kOpaque &&
				 shown.rgba[((apps::kMessageBoxAt[1] + 24) * apps::kScreenWidth + 24) * render::kRgbaBytes] != 0);  // the paper
		PT_CHECK(frame(std::nullopt) && menus->legend()->waiting());  // a printed page waits
		PT_CHECK(frame(input::Action::Confirm));
		++keys;
	}
	PT_CHECK(keys == 3);  // entry 14's page and entry 16's two
	PT_CHECK(menus->legend() && menus->legend()->phase() == apps::LegendPhase::Running);
	for (std::uint32_t f = 1; f < apps::kRunning; ++f) {
		frame(input::Action::Confirm);
	}
	PT_CHECK(menus->legend() && (*game)->scripts().screen == script::Screen::Legend);
	PT_CHECK(frame(std::nullopt) && !menus->legend() && !(*game)->scripts().screen);
	PT_CHECK(errors.empty());
	std::printf("field_menu_test: 763's scene prints its two messages and closes on its time\n");
}

// The Pokédex in play (pokedex-screen.md): given, it is the menu's first entry; Confirm opens the list page over the
// whole screen, Confirm on Turtwig its entry page, Right its area page, Right again its size page, Left back each time,
// Cancel goes back to the list and then to the menu. Each page is drawn as dexListPicture, dexEntryPicture,
// dexAreaPicture and dexSizePicture draw it, with Turtwig's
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
	options.scripts.dexGenders = true;  // the forms page given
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
	// Right: the cry page, Turtwig's picture at rest; Right again: the size page's height check, the boy's picture
	// beside Turtwig's.
	PT_CHECK(menus->step(**game, press(Action::Right)) && menus->dex()->cry && !menus->dex()->size);
	auto cryArt = apps::readDexCryArt(tree);
	PT_CHECK(cryArt && shownIs(apps::dexCryPicture(*art, *page, *cryArt, sheet)));
	PT_CHECK(menus->step(**game, press(Action::Right)) && menus->dex()->size && menus->dexSize());
	auto sizeArt = apps::readDexSizeArt(tree);
	auto size = turtwig ? apps::dexSize(art->lists, 387, turtwig->height, {}, false) : std::unexpected(turtwig.error());
	auto boy = apps::trainerFront(tree, 0);
	PT_CHECK(sizeArt && size && boy && menus->dexSize()->scale == size->scale &&
			 shownIs(apps::dexSizePicture(*art, *page, *sizeArt, *size, sheet, &*boy)));
	// Right: its weight check, Turtwig against the boy; Left back to the height check.
	PT_CHECK(menus->step(**game, press(Action::Right)) && menus->dex()->weight && menus->dexWeight() &&
			 menus->dexWeight()->trainerWeight == 380 && turtwig &&
			 menus->dexWeight()->weight == art->lists.weight[387]);
	// Right: the forms page, Turtwig's one form seen (play keeps no genders: male), its front and back pictures;
	// Right shows the next form, the same one; Left back to the weight check.
	PT_CHECK(menus->step(**game, press(Action::Right)) && menus->dex()->forms && menus->dexForms() &&
			 menus->dexForms()->forms.size() == 1 && menus->dexForms()->forms[0].word == 13);
	auto formsArt = apps::readDexFormsArt(tree);
	auto back = assets::pokemonSprite(tree, {387, true});
	PT_CHECK(formsArt && back && menus->dexForms() &&
			 shownIs(apps::dexFormsPicture(*art, *page, *formsArt, *menus->dexForms(), 0,
										   {sheet, &back->picture, std::int32_t{back->height}})));
	PT_CHECK(menus->step(**game, press(Action::Right)) && menus->dex()->forms && menus->dex()->form == 1);
	PT_CHECK(menus->step(**game, press(Action::Left)) && !menus->dex()->forms && !menus->dexForms() &&
			 menus->dex()->weight);
	PT_CHECK(menus->step(**game, press(Action::Left)) && !menus->dex()->weight && !menus->dexWeight() && menus->dexSize());
	PT_CHECK(menus->step(**game, press(Action::Left)) && menus->dex()->cry && !menus->dexSize());
	PT_CHECK(menus->step(**game, press(Action::Left)) && menus->dex()->area && !menus->dex()->cry && menus->dexArea());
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

}  // namespace pt::field_menu_test
