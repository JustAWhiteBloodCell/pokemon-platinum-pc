// 171's box screen served in play (docs/design/boxes.md, Play): the field menus open it, its picks move Pokémon by
// sim::boxes' rules, B and NO close it, and the save then holds the moves.
#include <cstdio>

#include "apps/field_menu.h"
#include "apps/play.h"
#include "rom_fixture.h"

using namespace pt;
#include "play.h"

namespace pt::play_test {
namespace {

constexpr std::uint32_t kTrainerId = 0xC8CE7175;

formats::PartyMember member(std::uint16_t species, std::uint32_t personality) {
	constexpr std::uint16_t kTackle = 33;
	formats::PartyMember m;
	m.personality = personality;
	m.section(0)[0] = static_cast<std::uint8_t>(species & 0xFF);
	m.section(0)[1] = static_cast<std::uint8_t>(species >> 8);
	for (std::size_t i = 0; i < 4; ++i) {
		m.section(0)[4 + i] = static_cast<std::uint8_t>(kTrainerId >> 8 * i);
	}
	m.section(1)[0] = kTackle;
	m.battle[4] = 6;
	m.battle[6] = m.battle[8] = 20;
	return m;
}

// Whether the picture shows: no fade, or the last one a fade in that has run its frames, and the screens not blank.
bool pictureShown(const script::ScriptState &s) {
	return !s.screensBlank && (!s.fade || (s.fade->in && s.fade->elapsed >= script::fadeFrames(*s.fade)));
}

}  // namespace

void boxesServed(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kTurtwig = 387, kChimchar = 390;
	auto blank = formats::readSave(blankChip());
	PT_CHECK(blank.has_value());
	if (!blank)
		return;
	formats::Save s = *blank;
	s.zone = 342;
	s.x = 115;
	s.y = 854;
	s.trainerId = kTrainerId;
	s.party = {member(kTurtwig, 0x8F5A81AF), member(kChimchar, 0x12345678)};
	// Turtwig's PP Ups, a byte a move: Tackle's 35 PP go to 42 with one in the box, Withdraw's 40 to 64 with three.
	constexpr std::size_t kPpUpsAt = 0x0C;
	constexpr std::uint8_t kWithdraw = 110;
	const std::array<std::uint8_t, 4> kMost{42, 64, 0, 0};
	s.party[0].section(1)[2] = kWithdraw;
	s.party[0].section(1)[kPpUpsAt] = 1;
	s.party[0].section(1)[kPpUpsAt + 1] = 3;
	auto file = formats::writeSave(blankChip(), s);
	auto save = file ? formats::readSave(*file) : blank;
	PT_CHECK(file && save);
	if (!file || !save)
		return;
	const fs::Tree tree(image);
	const auto open = [&](std::uint16_t mode, const formats::Save &from, const std::vector<std::uint8_t> &bytes) {
		apps::PlayOptions o = base;
		PT_CHECK(apps::startFromSave(from, o).has_value());
		o.saveFile = bytes;
		o.scripts.screen = script::Screen::Boxes;
		o.scripts.screenWords = {mode, 0};
		return apps::Game::create(image, o);
	};
	auto menus = apps::FieldMenus::create(tree);
	auto game = open(0, *save, *file);
	PT_CHECK(menus && game);
	if (!menus || !game)
		return;
	std::vector<std::string> errors;
	const auto press = [&](input::Action a) {
		input::Actions k;
		k.set(static_cast<std::size_t>(a));
		(void)apps::stepMenusInPlay(*menus, **game, k, input::Actions{}, errors);
	};
	(void)apps::stepMenusInPlay(*menus, **game, {}, {}, errors);
	PT_CHECK(menus->boxes() && menus->boxes()->inParty() && menus->boxes()->shown().party.size() == 2);
	// A, STORE, box 1: member 0 goes into box 1's first slot at once.
	press(input::Action::Confirm);
	press(input::Action::Confirm);
	press(input::Action::Confirm);
	PT_CHECK((*game)->wild().party.size() == 1 && (*game)->wild().party[0].species == kChimchar);
	PT_CHECK(menus->boxes() && menus->boxes()->shown().party.size() == 1 && menus->boxes()->shown().slots[0]);
	// The last one is refused with message 6.
	press(input::Action::Confirm);
	press(input::Action::Confirm);
	press(input::Action::Confirm);
	PT_CHECK(menus->boxes() && menus->boxes()->message() == 6 && (*game)->wild().party.size() == 1);
	press(input::Action::Confirm);
	// B, NO: the screen closes and the script goes on.
	press(input::Action::Cancel);
	press(input::Action::Down);
	press(input::Action::Confirm);
	(void)apps::stepMenusInPlay(*menus, **game, {}, {}, errors);
	PT_CHECK(errors.empty() && !menus->boxes() && !(*game)->scripts().screen);
	auto out = (*game)->saveBytes();
	auto back = out ? formats::readSave(*out) : std::unexpected(out.error());
	PT_CHECK(back && back->party.size() == 1 && back->boxes[0] && back->boxes[0]->species() == kTurtwig);
	if (!back)
		return;
	PT_CHECK(back->boxes[0] && back->boxes[0]->pp(0) == kMost[0] && back->boxes[0]->pp(1) == kMost[1] &&
			 back->boxes[0]->section(1)[kPpUpsAt] == 1 && back->boxes[0]->section(1)[kPpUpsAt + 1] == 3);
	// From that save, withdraw: A, WITHDRAW takes box 1's first back to the party's end.
	game = open(1, *back, *out);
	PT_CHECK(game.has_value());
	if (!game)
		return;
	(void)apps::stepMenusInPlay(*menus, **game, {}, {}, errors);
	PT_CHECK(menus->boxes() && !menus->boxes()->inParty() && menus->boxes()->shown().slots[0]);
	press(input::Action::Confirm);
	press(input::Action::Confirm);
	const auto &party = (*game)->wild().party;
	PT_CHECK(errors.empty() && party.size() == 2 && party[1].species == kTurtwig && party[1].hp == party[1].maxHp);
	PT_CHECK(party[1].level > 0 && party[1].maxHp > 0 && party[1].pp == kMost);
	press(input::Action::Cancel);
	press(input::Action::Down);
	press(input::Action::Confirm);
	(void)apps::stepMenusInPlay(*menus, **game, {}, {}, errors);
	PT_CHECK(!menus->boxes());
	// Move, from the first save: PARTY POKéMON, member 1, MOVE, EXIT, box 1's first slot, PLACE.
	game = open(2, *save, *file);
	PT_CHECK(game.has_value());
	if (!game)
		return;
	(void)apps::stepMenusInPlay(*menus, **game, {}, {}, errors);
	for (const input::Action a : {input::Action::Down, input::Action::Down, input::Action::Down, input::Action::Down,
								  input::Action::Down, input::Action::Confirm, input::Action::Right,
								  input::Action::Confirm, input::Action::Confirm, input::Action::Down,
								  input::Action::Down, input::Action::Down, input::Action::Confirm,
								  input::Action::Confirm, input::Action::Confirm}) {
		press(a);
	}
	const auto &moved = (*game)->wild();
	PT_CHECK(errors.empty() && moved.party.size() == 1 && moved.party[0].species == kTurtwig);
	PT_CHECK(sim::boxes::filled(moved.boxes.slots[0]) && menus->boxes() && menus->boxes()->shown().slots[0]);
	press(input::Action::Cancel);
	press(input::Action::Down);
	press(input::Action::Confirm);
	(void)apps::stepMenusInPlay(*menus, **game, {}, {}, errors);
	PT_CHECK(!menus->boxes());
	// Move items, as tools/harness/box_items.py presses, Turtwig holding a Potion: PARTY POKéMON, member 0, TAKE; EXIT,
	// B, YES puts it in the Bag; A, B, NO closes. The save then has Turtwig holding none and one more Potion.
	constexpr std::uint16_t kPotion = 17;
	formats::Save held = *save;
	held.party[0].section(0)[2] = kPotion;
	auto heldFile = formats::writeSave(blankChip(), held);
	auto heldSave = heldFile ? formats::readSave(*heldFile) : std::unexpected(heldFile.error());
	PT_CHECK(heldSave && heldSave->party[0].item() == kPotion);
	if (!heldSave)
		return;
	const std::uint32_t potions = heldSave->itemCount(kPotion);
	game = open(3, *heldSave, *heldFile);
	PT_CHECK(game.has_value());
	if (!game)
		return;
	(void)apps::stepMenusInPlay(*menus, **game, {}, {}, errors);
	using input::Action;
	for (const Action a : {Action::Down, Action::Down, Action::Down, Action::Down, Action::Down, Action::Confirm,
						   Action::Confirm, Action::Confirm}) {
		press(a);
	}
	PT_CHECK(errors.empty() && (*game)->wild().party[0].item == 0 && menus->boxes()->shown().hand == kPotion);
	for (const Action a : {Action::Down, Action::Down, Action::Down, Action::Confirm, Action::Cancel, Action::Confirm}) {
		press(a);
	}
	PT_CHECK(errors.empty() && menus->boxes() && menus->boxes()->message() == apps::kStowedMessage);
	for (const Action a : {Action::Confirm, Action::Cancel, Action::Down, Action::Confirm}) {
		press(a);
	}
	(void)apps::stepMenusInPlay(*menus, **game, {}, {}, errors);
	PT_CHECK(errors.empty() && !menus->boxes() && !(*game)->scripts().screen);
	auto itemsOut = (*game)->saveBytes();
	auto itemsBack = itemsOut ? formats::readSave(*itemsOut) : std::unexpected(itemsOut.error());
	PT_CHECK(itemsBack && itemsBack->party[0].item() == 0 && itemsBack->itemCount(kPotion) == potions + 1);
	// Compare: on the title JUMP to three boxes on makes that box current, in the state and the save; then Up, A opens
	// the party and side 0 shows Turtwig's level, stats and moves.
	game = open(4, *save, *file);
	PT_CHECK(game.has_value());
	if (!game)
		return;
	(void)apps::stepMenusInPlay(*menus, **game, {}, {}, errors);
	const auto jumped = static_cast<std::uint8_t>(((*game)->wild().boxes.current + 3) % sim::boxes::kBoxCount);
	for (const Action a : {Action::Confirm, Action::Confirm, Action::Right, Action::Right, Action::Right, Action::Confirm}) {
		press(a);
	}
	auto jumpedOut = (*game)->saveBytes();
	auto jumpedBack = jumpedOut ? formats::readSave(*jumpedOut) : std::unexpected(jumpedOut.error());
	PT_CHECK(errors.empty() && (*game)->wild().boxes.current == jumped && jumpedBack && jumpedBack->currentBox == jumped);
	press(Action::Up);
	press(Action::Confirm);
	const sim::battle::Battler &turtwig = (*game)->wild().party[0];
	const auto &left = menus->boxes() ? menus->boxes()->compared()[0] : std::nullopt;
	PT_CHECK(errors.empty() && left && left->species == kTurtwig && left->compared.level == turtwig.level);
	PT_CHECK(left && left->compared.stats[0] == turtwig.maxHp && left->compared.moves == turtwig.moves);
}

// The PC (script 2018; script-commands/700-799.md, Command 779), in zone 6 facing it: from its menu into the boxes, which fade the
// picture out; the boxes closed, 779 lets the script on, its fade in shows the picture, and B logs off.
void pcThroughBoxes(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kPcScript = 2018, kCenter = 6;
	constexpr int kFrames = 3000, kPressEvery = 10;
	apps::PlayOptions options = base;
	options.zone = kCenter;  // a Pokémon Center, below its PC (tools/harness/script_pc_paths.py)
	options.at = std::array<std::int32_t, 2>{12, 4};
	options.facing = sim::Facing::Up;
	sim::battle::Battler member;
	member.species = 387;
	member.level = 5;
	member.hp = member.maxHp = 20;
	member.moves = {33, 0, 0, 0};
	options.party = {member};
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game)
		return;
	apps::Game &g = **game;
	PT_CHECK(g.startScript(kPcScript).has_value());
	bool boxes = false;
	for (int k = 0; k < kFrames && !g.scripts().contexts.empty(); ++k) {
		if (g.scripts().screen == script::Screen::Boxes) {
			boxes = true;
			PT_CHECK(g.closeBoxes().has_value());
			continue;
		}
		const bool press = k % kPressEvery == 0;
		// Before the boxes A picks each menu's first choice; after them B (pressed, as the input's run) backs out.
		auto stepped = boxes ? g.step(press ? sim::FieldInput{.run = true, .shift = true} : sim::FieldInput{})
							 : g.step({}, press);
		PT_CHECK(stepped.has_value());
		if (!stepped)
			return;
	}
	std::printf("play_test: the PC: boxes %d, ended %d, error '%s'\n", boxes, g.scripts().contexts.empty(),
				g.scriptError().c_str());
	PT_CHECK(boxes && g.scripts().contexts.empty() && g.scriptError().empty() && pictureShown(g.scripts()));
}

}  // namespace pt::play_test
