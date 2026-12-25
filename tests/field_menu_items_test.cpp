// The party and bag in play: picking a member, the item menu, throwing away, repels, naming, giving and medicine.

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

// 404's party screen in play (field-menus.md, The contest's pick): A on a member opens its menu, ENTER, SUMMARY and
// CANCEL for one that may enter, SUMMARY and CANCEL for one that may not; CANCEL or B goes back to the members, the
// cursor kept; ENTER answers the script with the member, and SUMMARY with the member and that it was SUMMARY.
void contestPickInPlay(const rom::Image &image) {
	const fs::Tree tree(image);
	for (const bool summary : {false, true}) {
		apps::PlayOptions options;
		options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
		options.zone = 342;
		options.at = std::array<std::int32_t, 2>{115, 854};
		constexpr std::uint16_t kTackle = 33, kGrowl = 45, kScratch = 10;
		const sim::battle::Battler turtwig{.species = 387, .level = 5, .hp = 20, .maxHp = 20, .moves = {kTackle, kGrowl}};
		options.party = {turtwig, sim::battle::Battler{.species = 390, .level = 5, .hp = 19, .maxHp = 19, .moves = {kScratch}}};
		options.scripts.partyScreen = true;
		options.scripts.contestPick = script::ContestPick{};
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
		const auto menuIs = [&](std::uint8_t member, bool able, std::uint8_t cursor) {
			return menus->contestMenu() == apps::ContestMenu{member, able, cursor};
		};
		PT_CHECK(press(std::nullopt) && menus->picking() && menus->party() == 0u && !menus->contestMenu());
		PT_CHECK(press(Action::Down) && press(Action::Confirm) && menuIs(1, false, 0));
		PT_CHECK(press(Action::Down) && menuIs(1, false, 1) && press(Action::Confirm) && !menus->contestMenu());
		PT_CHECK(menus->picking() && menus->party() == 1u && (*game)->scripts().partyScreen);
		PT_CHECK(press(Action::Up) && press(Action::Confirm) && menuIs(0, true, 0));
		PT_CHECK(press(Action::Cancel) && !menus->contestMenu() && menus->party() == 0u);
		PT_CHECK(press(Action::Confirm) && menuIs(0, true, 0));
		PT_CHECK((!summary || press(Action::Down)) && press(Action::Confirm));
		PT_CHECK(!menus->party() && !menus->picking() && !menus->contestMenu() && errors.empty());
		const auto &s = (*game)->scripts();
		PT_CHECK(!s.partyScreen && s.partyPick == 0 && s.contestPick && s.contestPick->summary == summary);
	}
	std::printf("field_menu_test: 404's party screen opens a member's menu, enters it and picks SUMMARY\n");
}

// 477's team pick in play (field-menus.md, The Tower's team pick): A on a member opens ENTER (NO ENTRY once picked),
// SUMMARY and CANCEL, an egg's only SUMMARY and CANCEL; CONFIRM refuses two of a species and too few, the refusal
// staying until a key; then a click on CONFIRM answers the script with the picks in order, and B leaves with none.
void teamPickInPlay(const rom::Image &image) {
	const fs::Tree tree(image);
	for (const bool leave : {false, true}) {
		apps::PlayOptions options;
		options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
		options.zone = 342;
		options.at = std::array<std::int32_t, 2>{115, 854};
		const sim::battle::Battler turtwig{.species = 387, .level = 50, .hp = 20, .maxHp = 20};
		options.party = {turtwig, sim::battle::Battler{.species = 390, .level = 50, .hp = 19, .maxHp = 19},
						 sim::battle::Battler{.species = 393, .level = 1, .hp = 0, .maxHp = 0}, turtwig,
						 sim::battle::Battler{.species = 399, .level = 30, .hp = 30, .maxHp = 30}};
		options.party[2].egg = true;
		options.scripts.teamPickScreen = script::TeamPickAsk{3};
		auto game = apps::Game::create(image, options);
		auto menus = apps::FieldMenus::create(tree);
		PT_CHECK(game && menus);
		if (!game || !menus) {
			return;
		}
		std::vector<std::string> errors;
		const auto press = [&](std::optional<input::Action> a, const input::Pointer &pointer = {}) {
			input::Actions pressed;
			if (a) {
				pressed.set(static_cast<std::size_t>(*a));
			}
			return apps::stepMenusInPlay(*menus, **game, pressed, {}, errors, pointer);
		};
		using input::Action;
		using apps::TeamItem;
		using Items = std::vector<TeamItem>;
		const auto items = [&] { return menus->team() && menus->team()->menu ? menus->team()->menu->items : Items{}; };
		const auto picks = [&] { return menus->team() ? menus->team()->picks : std::vector<std::uint8_t>{}; };
		const auto to = [&](std::uint8_t stop) {
			while (menus->party() && *menus->party() != stop) {
				PT_CHECK(press(Action::Down));
			}
		};
		const auto take = [&](std::uint8_t member, std::uint8_t row) {
			to(member);
			PT_CHECK(press(Action::Confirm) && menus->team()->menu);
			for (std::uint8_t r = 0; r < row; ++r) {
				PT_CHECK(press(Action::Down));
			}
			PT_CHECK(press(Action::Confirm) && !menus->team()->menu);
		};
		PT_CHECK(press(std::nullopt) && menus->team() && menus->party() == 0u);
		if (leave) {
			take(0, 0);
			PT_CHECK(press(Action::Cancel) && !menus->team() && !menus->party());
			PT_CHECK((*game)->scripts().teamPick && (*game)->scripts().teamPick->empty() && errors.empty());
			continue;
		}
		PT_CHECK(press(Action::Confirm) && (items() == Items{TeamItem::Enter, TeamItem::Summary, TeamItem::Cancel}));
		PT_CHECK(press(Action::Confirm) && (picks() == std::vector<std::uint8_t>{0}));
		PT_CHECK(press(Action::Confirm) && (items() == Items{TeamItem::Remove, TeamItem::Summary, TeamItem::Cancel}));
		PT_CHECK(press(Action::Cancel) && !menus->team()->menu && menus->party() == 0u);
		to(2);
		PT_CHECK(press(Action::Confirm) && (items() == Items{TeamItem::Summary, TeamItem::Cancel}) && press(Action::Cancel));
		take(3, 0);
		take(1, 0);
		PT_CHECK((picks() == std::vector<std::uint8_t>{0, 3, 1}));
		to(5);  // CONFIRM, the stop after the five members
		PT_CHECK(press(Action::Confirm) && menus->team()->refusal == apps::TeamRefusal::SameSpecies);
		PT_CHECK(std::ranges::count(menus->sounds(), apps::kBuzzerSound) == 1);
		PT_CHECK(press(Action::Down) && !menus->team()->refusal && menus->party() == 5u);
		take(3, 0);  // NO ENTRY: the later picks move up
		PT_CHECK((picks() == std::vector<std::uint8_t>{0, 1}));
		to(5);
		PT_CHECK(press(Action::Confirm) && menus->team()->refusal == apps::TeamRefusal::TooFew && press(Action::Confirm));
		take(4, 0);
		const input::Pointer onConfirm{std::array<float, 2>{232.0F / 256.0F, 152.0F / 192.0F}, true, true, false};
		PT_CHECK(press(std::nullopt, onConfirm) && !menus->team() && !menus->party() && errors.empty());
		const auto &s = (*game)->scripts();
		PT_CHECK(!s.teamPickScreen && (s.teamPick == std::vector<std::uint8_t>{0, 1, 4}));
	}
	// The picture: CONFIRM's box lit on its stop and CANCEL's not; the labels where the HP is, the order for a pick.
	auto partyArt = apps::readPartyArt(tree);
	auto teamArt = partyArt ? apps::readTeamArt(tree, partyArt->font, 3) : std::unexpected(partyArt.error());
	PT_CHECK(teamArt && !teamArt->orders[0].empty() && !teamArt->confirm.empty());
	if (teamArt) {
		const apps::PartyMemberShown shown{{}, std::nullopt, 50, 20, 20, 387, apps::HeldMark::None, true};
		const std::vector<std::optional<apps::PartyMemberShown>> members{shown, shown};
		const auto picture = [&](std::uint8_t cursor, std::vector<std::uint8_t> picked) {
			render::Picture out = apps::partyPicture(*partyArt, members, cursor, {}, {}, nullptr, false, false, true);
			apps::drawTeamLabels(out, *partyArt, *teamArt, members, picked);
			apps::drawConfirmBox(out, *partyArt, *teamArt, cursor == members.size());
			return out;
		};
		const auto boxes = [](const render::Picture &p) {
			std::vector<std::uint8_t> out;  // the right column's two boxes, CONFIRM's over CANCEL's
			for (std::uint32_t y = 140; y < 188; ++y) {
				const std::size_t at = (std::size_t{y} * 256 + 208) * 4;
				out.insert(out.end(), p.rgba.begin() + static_cast<std::ptrdiff_t>(at), p.rgba.begin() + static_cast<std::ptrdiff_t>(at + 48 * 4));
			}
			return out;
		};
		const render::Picture onConfirm = picture(2, {}), onCancel = picture(3, {}), onMember = picture(0, {});
		PT_CHECK(boxes(onConfirm) != boxes(onCancel) && boxes(onConfirm) != boxes(onMember) && boxes(onCancel) != boxes(onMember));
		PT_CHECK(onMember.rgba != picture(0, {1}).rgba && picture(0, {1}).rgba != picture(0, {0}).rgba);
	}
	std::printf("field_menu_test: 477's team pick enters, removes, refuses and confirms by key and mouse\n");
}

// 656's Day Care pick in play (party screen mode 18): the cursor starts on 656's slot; A on a member opens the menu
// with the pick's word first, an egg's without it; the pick answers 657 with the member, B on the list with none.
void dayCarePickInPlay(const rom::Image &image) {
	const fs::Tree tree(image);
	for (const bool back : {false, true}) {
		apps::PlayOptions options;
		options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
		options.zone = 342;
		options.at = std::array<std::int32_t, 2>{115, 854};
		options.party = {sim::battle::Battler{.species = 387, .level = 5, .hp = 20, .maxHp = 20},
						 sim::battle::Battler{.species = 390, .level = 5, .hp = 19, .maxHp = 19}};
		options.party[0].egg = true;
		options.scripts.partyScreen = true;
		options.scripts.contestPick = script::ContestPick{.cursor = 1, .dayCare = true};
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
		PT_CHECK(press(std::nullopt) && menus->picking() && menus->party() == 1u);
		PT_CHECK(press(Action::Up) && press(Action::Confirm) && (menus->contestMenu() == apps::ContestMenu{0, false, 0, true}));
		PT_CHECK(press(Action::Cancel) && !menus->contestMenu());
		if (back) {
			PT_CHECK(press(Action::Cancel) && !menus->picking());
		} else {
			PT_CHECK(press(Action::Down) && press(Action::Confirm) && (menus->contestMenu() == apps::ContestMenu{1, true, 0, true}));
			PT_CHECK(press(Action::Confirm) && !menus->picking());
		}
		const auto &s = (*game)->scripts();
		PT_CHECK(!s.partyScreen && s.partyPick == (back ? script::kNoPartyPick : 1) && errors.empty());
		PT_CHECK(s.contestPick && s.contestPick->dayCare && !s.contestPick->summary);
	}
	std::printf("field_menu_test: 656's party screen starts on its slot, picks a member or none\n");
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
	constexpr std::uint16_t kPotion = 17, kAntidote = 18, kFullRestore = 23, kCalcium = 49, kOran = 155, kPomeg = 169,
							kMaxHp = 23;
	constexpr std::uint8_t kFriendly = 70, kMost = 255;
	constexpr std::uint8_t kMid = 4;
	struct Case {
		std::uint16_t item, hp;
		std::uint32_t status;
		int sound, letters, used;  // frames, 0 for none
		std::uint16_t entry;
		std::uint8_t effort = 0, friendship = kFriendly;
	};
	for (const Case c : {Case{kPotion, 3, 0, 5, 45, 3, apps::kRestoredEntry},
						 Case{kFullRestore, kMaxHp, sim::battle::kPoisoned, 5, 7, 3, apps::kHealthyEntry},
						 Case{kAntidote, kMaxHp, sim::battle::kPoisoned, 6, 6, 3, apps::kPoisonCuredEntry},
						 Case{kPotion, kMaxHp, 0, 0, 3, 0, apps::kNoEffectEntry},
						 // tools/harness/menu_bag_items.py
						 Case{kOran, 3, 0, 5, 25, 3, apps::kRestoredEntry},
						 Case{kCalcium, kMaxHp, 0, 7, 6, 3, apps::kTrainedEntry},
						 Case{kPomeg, kMaxHp, 0, 0, 6, 3, apps::kLoweredFriendlierEntry, 50},
						 Case{kPomeg, kMaxHp, 0, 0, 6, 3, apps::kLoweredEntry, 50, kMost},
						 Case{kPomeg, kMaxHp, 0, 0, 6, 3, apps::kFriendlierEntry},
						 Case{kPomeg, kMaxHp, 0, 0, 3, 0, apps::kNoEffectEntry, 0, kMost}}) {
		sim::battle::Battler member;
		member.hp = c.hp;
		member.maxHp = kMaxHp;
		member.status = c.status;
		member.effort[0] = c.effort;
		member.friendship = c.friendship;
		const formats::item::Item &record = items->records[c.item];
		apps::Medicine m;
		m.item = c.item;
		PT_CHECK(!apps::medicineHpShown(m));  // each panel shows its own HP while a member is chosen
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
		PT_CHECK(c.hp == kMaxHp || full == 43 || c.item == kOran);
		PT_CHECK(apps::stepMedicine(m, *art, press(input::Action::Confirm), kMid) == apps::MedicineEnd::Back &&
				 m.sounds.empty());
	}
}

// Medicine in play (field-menus.md, Medicine): Sacred Ash revives the first and third members and is taken once, the
// second as it was; then with none fainted it is kept. An Ether asks for the move, and B there goes back to the member.
void medicineInPlay(const rom::Image &image) {
	const fs::Tree tree(image);
	apps::PlayOptions options;
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 342;
	options.at = std::array<std::int32_t, 2>{115, 854};
	constexpr std::uint16_t kAsh = 44, kEther = 38, kTackle = 33, kWithdraw = 110, kStack = 3, kMaxHp = 20, kHurt = 7;
	constexpr std::uint8_t kTacklePp = 35, kWithdrawLeft = 1;
	options.bag[static_cast<std::size_t>(formats::Pocket::medicine)] = {{kAsh, kStack}, {kEther, kStack}};
	const auto turtwig = [](std::uint16_t hp) {
		return sim::battle::Battler{.species = 387, .level = 5, .hp = hp, .maxHp = kMaxHp,
									.moves = {kTackle, kWithdraw, 0, 0}, .pp = {kTacklePp, kWithdrawLeft, 0, 0}};
	};
	options.party = {turtwig(0), turtwig(kHurt), turtwig(0)};
	auto game = apps::Game::create(image, options);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(game && menus);
	if (!game || !menus) {
		return;
	}
	using input::Action;
	std::vector<std::string> errors;
	const auto step = [&](Action a) { return apps::stepMenusInPlay(*menus, **game, press(a), {}, errors); };
	const auto wait = [&](int frames) {
		for (int k = 0; k < frames; ++k) {
			(void)apps::stepMenusInPlay(*menus, **game, {}, {}, errors);
		}
	};
	const auto count = [&](std::uint16_t item) {
		return sim::bag::count((*game)->wild().bag, (*game)->itemPockets(), item).value_or(0);
	};
	const auto &party = (*game)->wild().party;
	constexpr int kAnswered = 200;  // frames for a count of 20 HP and the answer's letters
	PT_CHECK(step(Action::Menu) && step(Action::Down) && step(Action::Confirm) && step(Action::Right) && menus->pockets());
	(void)step(Action::Confirm);
	(void)step(Action::Confirm);
	PT_CHECK(menus->medicine().has_value());
	wait(kAnswered);
	PT_CHECK(party[0].hp == kMaxHp && party[2].hp == 0 && count(kAsh) == kStack);
	(void)step(Action::Confirm);
	wait(kAnswered);
	PT_CHECK(party[1].hp == kHurt && party[2].hp == kMaxHp && count(kAsh) == kStack && menus->medicine());
	(void)step(Action::Confirm);
	wait(1);
	PT_CHECK(!menus->medicine() && menus->pockets() && count(kAsh) == kStack - 1);
	(void)step(Action::Confirm);
	(void)step(Action::Confirm);
	wait(kAnswered);
	PT_CHECK(menus->medicine() && menus->medicine()->stage == apps::MedicineStage::NoEffect);
	(void)step(Action::Confirm);
	PT_CHECK(!menus->medicine() && count(kAsh) == kStack - 1);
	(void)step(Action::Down);
	(void)step(Action::Confirm);
	(void)step(Action::Confirm);
	(void)step(Action::Confirm);
	PT_CHECK(menus->medicine() && menus->medicine()->stage == apps::MedicineStage::Picking);
	(void)step(Action::Cancel);
	PT_CHECK(menus->medicine() && menus->medicine()->stage == apps::MedicineStage::Choosing);
	(void)step(Action::Confirm);
	(void)step(Action::Down);
	(void)step(Action::Confirm);
	wait(kAnswered);
	PT_CHECK(party[0].pp[1] == kWithdrawLeft + 10 && party[0].pp[0] == kTacklePp && count(kEther) == kStack - 1);
	(void)step(Action::Confirm);
	PT_CHECK(!menus->medicine() && menus->pockets() && errors.empty());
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

}  // namespace pt::field_menu_test
