// Field moves, the registered item, Strength, and the screens scripts open in play: the mart, the starter, trades,
// naming, the phrase and the autograph.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <numbers>
#include <optional>
#include <sstream>
#include <set>
#include <string>
#include <vector>

#include "apps/field_menu.h"
#include "apps/play.h"
#include "apps/pocket_screen_menu.h"
#include "apps/swirl_screen.h"
#include "assets/zone_people.h"
#include "rom_fixture.h"
#include "sim/eggs.h"

using namespace pt;
#include "play.h"

using namespace pt;

namespace pt::play_test {

// The mart in play (shop-screen.md, In play): list 8's stock as tools/harness/script_shop.py read it, 327's by the
// badges, a purchase and a sale through the game, and the close that lets the script go on.
// A facing the pond in Twinleaf starts Surf's script (10004) only with badge 3 and a member who knows Surf
// (field-movement.md, Facing a field move's tile).
void fieldMoveStart(const rom::Image &image, apps::PlayOptions options) {
	options.zone = 411;
	options.at = std::array<std::int32_t, 2>{108, 890};
	options.facing = sim::Facing::Down;
	options.scripts = {};
	sim::battle::Battler member;
	member.species = 387;
	member.level = 30;
	member.hp = member.maxHp = 80;
	member.moves = {33, 57, 0, 0};
	const auto starts = [&](std::uint8_t badges, bool surfer) {
		options.badges = badges;
		member.moves[1] = surfer ? 57 : 0;
		options.party = {member};
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game) {
			return false;
		}
		PT_CHECK((*game)->step({}, true).has_value());
		return !(*game)->scripts().contexts.empty() && (*game)->scripts().number == 10004;
	};
	PT_CHECK(starts(1u << 3, true));
	PT_CHECK(!starts(1u << 3, false));
	PT_CHECK(!starts(0, true));
}

// 60's ask (script-commands/000-099.md, Command 60): with no script running the field menu opens with no key, its
// sound plays, and the ask is cleared; without it, nothing opens.
void menuAfterScript(const rom::Image &image, apps::PlayOptions options) {
	options.zone = 411;
	options.at = std::array<std::int32_t, 2>{105, 876};
	options.scripts = {};
	const fs::Tree tree(image);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(menus.has_value());
	for (const bool asked : {false, true}) {
		options.scripts.menuAfter = asked;
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		if (!game || !menus) {
			return;
		}
		std::vector<std::string> errors;
		PT_CHECK(apps::stepMenusInPlay(*menus, **game, {}, {}, errors) == asked && errors.empty());
		PT_CHECK(menus->menu().has_value() == asked && !(*game)->scripts().menuAfter);
		PT_CHECK(asked == std::ranges::contains(menus->sounds(), apps::kOpenSound));
	}
}

// Y in play (field-movement.md, The bicycle): with the Bicycle registered it gets on and off in Twinleaf; with nothing
// registered it shows bank 7 entry 99, which holds the player until it is out and A closes it; in the bedroom the
// check refuses with bank 213 entry 36 and the player stays on foot.
void registeredItem(const rom::Image &image, apps::PlayOptions options) {
	options.zone = 411;
	options.at = std::array<std::int32_t, 2>{105, 876};
	options.facing = sim::Facing::Down;
	options.scripts = {};
	options.registered = apps::kBicycle;
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	apps::Game &g = **game;
	PT_CHECK(g.registered() == apps::kBicycle && g.pressItem().has_value() && g.state().ride == sim::Ride::Bike);
	PT_CHECK(g.pressItem().has_value() && g.state().ride == sim::Ride::Walk);
	g.setRegistered(0);
	PT_CHECK(g.pressItem().has_value() && g.scripts().fieldNote && g.box().shown == (script::Message{7, 99}));
	const auto z = g.state().z;
	constexpr sim::FieldInput down{0, 1, false};
	for (int k = 0; k < kPrintedFrames; ++k) {
		PT_CHECK(g.step(down).has_value());
	}
	PT_CHECK(g.state().z == z && g.scripts().fieldNote && g.box().out());
	PT_CHECK(g.step({}, true).has_value() && !g.scripts().fieldNote && !g.box().shown);
	for (int k = 0; k < 40; ++k) {
		PT_CHECK(g.step(down).has_value());
	}
	PT_CHECK(g.state().z > z);
	options.zone = 415;
	options.at = std::array<std::int32_t, 2>{4, 6};
	options.registered = apps::kBicycle;
	auto inside = apps::Game::create(image, options);
	PT_CHECK(inside.has_value());
	if (inside) {
		PT_CHECK((*inside)->pressItem().has_value() && (*inside)->state().ride == sim::Ride::Walk &&
				 (*inside)->box().shown == (script::Message{213, 36}));
	}
}

// Strength in play (field-movement.md, Strength): the boulder's own script, talked to with a member that knows
// Strength, sets flag 0x962, and holding down then pushes the boulder a tile.
void strengthPush(const rom::Image &image, apps::PlayOptions options) {
	options.rules = std::string(PT_SOURCE_DIR) + "/scripts/field";
	options.zone = 245;
	options.at = std::array<std::int32_t, 2>{41, 33};
	options.facing = sim::Facing::Down;
	options.scripts = {};
	options.badges = 0xFF;
	sim::battle::Battler member;
	member.species = 387;
	member.level = 30;
	member.hp = member.maxHp = 80;
	member.moves = {33, 70, 0, 0};
	options.party = {member};
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	const auto first = std::ranges::find_if(g.state().people, [](const sim::Person &p) {
		return p.look == sim::boulderLook && p.x == 41 && p.z == 34;
	});
	PT_CHECK(first != g.state().people.end());
	if (first == g.state().people.end()) {
		return;
	}
	const std::uint16_t index = first->index;
	const auto boulder = [&] {
		return std::ranges::find_if(g.state().people, [&](const sim::Person &p) { return p.index == index; });
	};
	PT_CHECK(g.step({}, true).has_value());
	PT_CHECK(!g.scripts().contexts.empty());
	for (int k = 0; k < 2000 && !g.scripts().contexts.empty(); ++k) {
		PT_CHECK(g.step({}, k % 8 == 0).has_value());
	}
	PT_CHECK(g.scripts().contexts.empty() && g.scriptError().empty());
	PT_CHECK(script::flag(g.scripts(), sim::strengthFlag).value_or(false));
	int frames = 0;
	for (; frames < 200 && boulder()->z == 34; ++frames) {
		PT_CHECK(g.step({0, 1}).has_value());
	}
	PT_CHECK(boulder()->z == 35 && frames < 60);
}

void mart(const rom::Image &image, apps::PlayOptions options) {
	options.scripts.shop = script::Shop{false, 8};
	options.money = 1000;
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	const std::vector<std::uint16_t> list8{17, 26, 25, 24, 28, 18, 22, 19, 20, 21, 27};
	PT_CHECK(g.shopStock() == list8);
	PT_CHECK(g.prices().size() > 17 && g.prices()[17] == 300);
	PT_CHECK(g.buy(17, 3) == false && g.wild().money == 100);
	PT_CHECK(sim::bag::count(g.wild().bag, g.itemPockets(), 17) == 3);
	PT_CHECK(!g.buy(17, 1) && g.wild().money == 100);
	PT_CHECK(g.sell(17, 2) == 300u && g.wild().money == 400);
	PT_CHECK(sim::bag::count(g.wild().bag, g.itemPockets(), 17) == 1);
	const std::vector<std::uint8_t> bytes = g.save();
	g.closeShop();
	PT_CHECK(!g.scripts().shop && !g.shopStock() && !g.buy(17, 1) && !g.sell(17, 1));
	PT_CHECK(g.load(bytes).has_value() && g.scripts().shop && g.wild().money == 400);

	options.scripts.shop = script::Shop{true, 0};
	for (const auto &[badges, size] : {std::pair<std::uint8_t, std::size_t>{0, 4}, {0b111, 13}, {0xFF, 19}}) {
		options.badges = badges;
		auto badged = apps::Game::create(image, options);
		PT_CHECK(badged && (*badged)->shopStock() && (*badged)->shopStock()->size() == size);
	}
}

// The starter screen's hand-off (script-commands/100-199.md, Commands 180 and 181): the pick goes to the scripts and
// closes the screen; with no screen open, or a cursor past 2, it is refused.
void starterPick(const rom::Image &image, apps::PlayOptions options) {
	auto shut = apps::Game::create(image, options);
	PT_CHECK(shut && !(*shut)->chooseStarter(0));
	options.scripts.starterScreen = true;
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	PT_CHECK(!g.chooseStarter(3) && g.scripts().starterScreen);
	PT_CHECK(g.chooseStarter(1).has_value() && !g.scripts().starterScreen && g.scripts().starterPick == 390);
}

// 553's trade, from play: the swap on the step that sees it, the demo's frames until kTradeFrames or its exit; 677's
// party screen closed with a member or none (script-commands/500-599.md, Commands 550-554).
void tradeFromPlay(const rom::Image &image, apps::PlayOptions options) {
	sim::battle::Battler lead;
	lead.species = 66;
	lead.level = 12;
	lead.hp = lead.maxHp = 34;
	lead.moves = {2, 0, 0, 0};
	options.party = {lead};
	options.scripts.partyScreen = true;
	script::TradeDemo asked;
	asked.trade = 0;
	asked.slot = 0;
	options.scripts.tradeDemo = asked;
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	PT_CHECK(!g.choosePartyMember(1) && g.scripts().partyScreen);
	PT_CHECK(g.choosePartyMember(0).has_value() && g.scripts().partyPick == 0 && !g.choosePartyMember(0));
	PT_CHECK(g.step({}).has_value());
	const auto &demo = g.scripts().tradeDemo;
	PT_CHECK(demo && demo->made && demo->given == 66 && demo->received == 63 && demo->frames == 0);
	PT_CHECK(demo && !demo->nickname.empty() && !demo->trainerName.empty());
	PT_CHECK(g.wild().party.size() == 1 && g.wild().party[0].species == 63 && g.wild().party[0].level == 12);
	int steps = 1;
	for (; g.scripts().tradeDemo && steps < script::kTradeFrames + 10; ++steps) {
		PT_CHECK(g.step({}).has_value());
	}
	PT_CHECK(steps == script::kTradeFrames);  // 553's step and the 2928 after it: the script goes on at the next
	// A slot past the party is refused.
	options.scripts.partyScreen = false;
	options.scripts.tradeDemo->slot = 2;
	auto past = apps::Game::create(image, options);
	PT_CHECK(past && !(*past)->step({}));
}

// Oreburgh's trader (zone 54, person 1, script file 60 entry 1; script-commands/500-599.md, Commands 550-554), end to
// end: the talk, YES, the party pick, the species check against 552's, the swap and its frames, flag 0x85, and the
// thanks; with a Pokémon the trainer does not want, no trade.
void oreburghTrade(const rom::Image &image, apps::PlayOptions options) {
	constexpr std::uint16_t kTraded = 0x85, kWanted = 66, kReceived = 63;
	const auto talk = [&](std::uint16_t species) {
		sim::battle::Battler member;
		member.species = species;
		member.level = 12;
		member.hp = member.maxHp = 36;
		member.moves = {2, 0, 0, 0};
		options.party = {member};
		options.zone = 54;
		options.at = std::array<std::int32_t, 2>{11, 8};
		options.facing = sim::Facing::Up;
		options.scripts = {};
		auto made = apps::Game::create(image, options);
		PT_CHECK(made.has_value());
		if (!made) {
			return std::tuple{false, false, std::uint16_t{0}};
		}
		apps::Game &g = **made;
		PT_CHECK(g.step({}, true).has_value() && g.state().talking.has_value());
		bool picked = false, demo = false;
		for (int k = 0; k < 6000 && !g.scripts().contexts.empty(); ++k) {
			if (g.scripts().partyScreen) {
				PT_CHECK(g.choosePartyMember(0).has_value());
				picked = true;
			}
			demo = demo || g.scripts().tradeDemo.has_value();
			PT_CHECK(g.step({}, k % 8 == 0).has_value());
		}
		const auto traded = script::flag(g.scripts(), kTraded);
		PT_CHECK(picked && g.scripts().contexts.empty() && traded && g.scriptError().empty());
		PT_CHECK(g.wild().party.size() == 1 && g.wild().party[0].level == 12 && !g.scripts().trade);
		return std::tuple{demo, traded && *traded, g.wild().party[0].species};
	};
	PT_CHECK(talk(kWanted) == std::tuple(true, true, kReceived));
	PT_CHECK(talk(387) == std::tuple(false, false, std::uint16_t{387}));
}

// 187's naming screen in play: the field menus open it for the member the script names and give its name back once;
// Game::nameMember answers the script, and a name with a letter becomes the member's nickname, saved with the
// IV word's bit 31 set, clear again when it is the species' name (script-commands/100-199.md, Command 187).
void namesMember(const rom::Image &image, const apps::PlayOptions &base) {
	auto blank = formats::readSave(blankChip());
	PT_CHECK(blank.has_value());
	if (!blank)
		return;
	formats::Save s = *blank;
	s.zone = 342;
	s.x = 115;
	s.y = 854;
	s.name.fill(0xFFFF);
	s.trainerId = 0xC8CE7175;
	formats::PartyMember m;
	m.personality = 0x8F5A81AF;
	m.section(0)[0] = 387 & 0xFF;
	m.section(0)[1] = 387 >> 8;
	for (std::size_t i = 0; i < 4; ++i)
		m.section(0)[4 + i] = static_cast<std::uint8_t>(0xC8CE7175u >> 8 * i);
	m.section(1)[0] = 33;
	m.battle[4] = 6;
	m.battle[6] = m.battle[8] = 20;
	s.party = {m};
	auto file = formats::writeSave(blankChip(), s);
	auto save = file ? formats::readSave(*file) : blank;
	PT_CHECK(file && save);
	if (!file || !save)
		return;
	const fs::Tree tree(image);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(menus.has_value());
	const auto named = [&](const std::vector<std::uint16_t> &letters) -> std::optional<formats::PartyMember> {
		apps::PlayOptions o = base;
		PT_CHECK(apps::startFromSave(*save, o).has_value());
		o.saveFile = *file;
		o.scripts.naming = script::Naming{0};
		auto game = apps::Game::create(image, o);
		PT_CHECK(game.has_value());
		if (!game || !menus)
			return std::nullopt;
		PT_CHECK(!menus->naming() && menus->step(**game, {}) && menus->naming());
		PT_CHECK(menus->naming()->length == script::kNicknameLength && menus->naming()->emptyKeeps);
		// The screen takes keys from kNamingKeysFrom frames after 187 (script-commands/100-199.md, Command 187).
		for (std::uint32_t f = 1; f <= apps::kNamingKeysFrom; ++f)
			PT_CHECK(menus->step(**game, {}));
		for (const std::uint16_t c : letters)
			menus->type(c);
		input::Actions start, ok;
		start.set(static_cast<std::size_t>(input::Action::Menu));
		ok.set(static_cast<std::size_t>(input::Action::Confirm));
		// The first press only shows the cursor, unless a letter was typed.
		PT_CHECK(menus->step(**game, start) && menus->step(**game, start) && menus->step(**game, ok) && !menus->naming());
		auto name = menus->takeName();
		PT_CHECK(name && *name == letters && !menus->takeName());
		PT_CHECK(name && (*game)->nameMember(*name).has_value() && !(*game)->nameMember({}));
		const auto &n = (*game)->scripts().naming;
		PT_CHECK(n && n->closed && n->written == !letters.empty());
		auto out = (*game)->saveBytes();
		auto back = out ? formats::readSave(*out) : std::unexpected(out.error());
		PT_CHECK(back && back->party.size() == 1);
		if (!back || back->party.empty())
			return std::nullopt;
		return back->party[0];
	};
	const auto bit = [](const formats::PartyMember &p) { return (p.section(1)[0x13] & 0x80) != 0; };
	if (auto kept = named({})) {
		PT_CHECK(kept->nickname() == m.nickname() && !bit(*kept));
	}
	if (auto given = named({0x12B, 0x12C})) {  // synthetic codes
		const auto c = given->nickname();
		PT_CHECK(c[0] == 0x12B && c[1] == 0x12C && c[2] == script::kNameEnd && c[3] == 0 && bit(*given));
	}
}

// 625's screen in play: the field menus open the naming screen for the stone's word, with no letters; OK with letters
// writes them, the end mark after them, into section 10 + 0x734, and with none leaves the save's word
// (script-commands/600-699.md, Command 625).
void namesStoneWord(const rom::Image &image, const apps::PlayOptions &base) {
	auto blank = formats::readSave(blankChip());
	PT_CHECK(blank.has_value());
	if (!blank)
		return;
	formats::Save s = *blank;
	s.zone = 342;
	s.x = 115;
	s.y = 854;
	s.stoneWord = {0x130, 0x131, 0x132, 0xFFFF};
	auto file = formats::writeSave(blankChip(), s);
	auto save = file ? formats::readSave(*file) : blank;
	const fs::Tree tree(image);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(file && save && menus);
	if (!file || !save || !menus)
		return;
	const auto named = [&](const std::vector<std::uint16_t> &letters) -> std::optional<script::StoneWord> {
		apps::PlayOptions o = base;
		PT_CHECK(apps::startFromSave(*save, o).has_value());
		o.saveFile = *file;
		o.scripts.naming = script::Naming{.stoneWord = true};
		auto game = apps::Game::create(image, o);
		PT_CHECK(game.has_value());
		if (!game)
			return std::nullopt;
		PT_CHECK(menus->step(**game, {}) && menus->naming());
		PT_CHECK(menus->naming() && menus->naming()->length == script::kStoneWordLength && menus->naming()->emptyKeeps);
		for (std::uint32_t f = 1; f <= apps::kNamingKeysFrom; ++f)
			PT_CHECK(menus->step(**game, {}));
		for (const std::uint16_t c : letters)
			menus->type(c);
		input::Actions start, ok;
		start.set(static_cast<std::size_t>(input::Action::Menu));
		ok.set(static_cast<std::size_t>(input::Action::Confirm));
		PT_CHECK(menus->step(**game, start) && menus->step(**game, start) && menus->step(**game, ok) && !menus->naming());
		auto name = menus->takeName();
		PT_CHECK(name && (*game)->nameMember(*name).has_value() && !(*game)->nameMember({}));
		const auto &n = (*game)->scripts().naming;
		PT_CHECK(n && n->closed && n->written == !letters.empty());
		auto out = (*game)->saveBytes();
		auto back = out ? formats::readSave(*out) : std::unexpected(out.error());
		PT_CHECK(back.has_value());
		return back ? std::optional(back->stoneWord) : std::nullopt;
	};
	if (auto kept = named({})) {
		PT_CHECK(*kept == s.stoneWord);
	}
	if (auto given = named({0x12B})) {  // a synthetic code
		PT_CHECK((*given)[0] == 0x12B && (*given)[1] == script::kNameEnd && (*given)[2] == 0x132);
	}
}

// 782's phrase screen in play: the field menus open it with the save's phrase and its unlocked words; quitting
// leaves 782's variable 0 and the phrase as it was, CONFIRM writes 1 and keeps the words, saved back with section 34
// (field-menus.md, The phrase screen).
void phraseServed(const rom::Image &image, const apps::PlayOptions &base) {
	auto blank = formats::readSave(blankChip());
	PT_CHECK(blank.has_value());
	if (!blank)
		return;
	formats::Save s = *blank;
	s.zone = 342;
	s.x = 115;
	s.y = 854;
	s.name.fill(0xFFFF);
	s.trainerId = 0xC8CE7175;
	formats::PartyMember m;
	m.personality = 0x8F5A81AF;
	m.section(0)[0] = 387 & 0xFF;
	m.section(0)[1] = 387 >> 8;
	for (std::size_t i = 0; i < 4; ++i)
		m.section(0)[4 + i] = static_cast<std::uint8_t>(0xC8CE7175u >> 8 * i);
	m.section(1)[0] = 33;
	m.battle[4] = 6;
	m.battle[6] = m.battle[8] = 20;
	s.party = {m};
	constexpr std::uint16_t kFirstWord = 1281, kThirdStatus = 1058, kVariable = 0x8004;
	s.phrase = {apps::kPhraseKind, 0, kFirstWord, apps::kNoPhraseWord};
	s.greetingsUnlocked = 0x3F;  // every greeting
	s.trendyUnlocked = 1;
	auto file = formats::writeSave(blankChip(), s);
	auto save = file ? formats::readSave(*file) : blank;
	PT_CHECK(file && save);
	if (!file || !save)
		return;
	const fs::Tree tree(image);
	auto menus = apps::FieldMenus::create(tree);
	PT_CHECK(menus.has_value());
	const auto press = [](input::Action a) {
		input::Actions out;
		out.set(static_cast<std::size_t>(a));
		return out;
	};
	// Opens the screen as 782 V (or 580 V W1 W2, 579 V W1) leaves the scripts, then presses `keys` 40 frames apart.
	// The save written after, and the variable V.
	constexpr std::uint16_t kWord1 = 0x8005, kWord2 = 0x8006;
	std::array<std::uint16_t, 2> chosen{};  // the word variables after the last screen
	const auto served = [&](const std::vector<input::Action> &keys, script::Screen screen = script::Screen::Phrase)
		-> std::optional<std::pair<formats::Save, std::uint16_t>> {
		apps::PlayOptions o = base;
		PT_CHECK(apps::startFromSave(*save, o).has_value());
		o.saveFile = *file;
		o.scripts.screen = screen;
		o.scripts.screenVariable = kVariable;
		o.scripts.screenWords = {kWord1, kWord2};
		auto game = apps::Game::create(image, o);
		PT_CHECK(game.has_value());
		if (!game || !menus)
			return std::nullopt;
		std::vector<std::string> errors;
		PT_CHECK(apps::stepMenusInPlay(*menus, **game, {}, {}, errors) && menus->phrase());
		if (!menus->phrase())
			return std::nullopt;
		const apps::PhraseView &view = menus->phrase()->view;
		const bool sentence = screen == script::Screen::Phrase;
		PT_CHECK(view.words[0] == (sentence ? kFirstWord : apps::kNoPhraseWord) &&
				 view.words[1] == apps::kNoPhraseWord && view.locks.greetings == 0x3F);
		PT_CHECK(view.groups[7] && view.groups[10] && !view.groups[0]);
		constexpr int kGap = 40;
		for (const input::Action k : keys) {
			for (int f = 0; f < kGap; ++f)  // the menus step the field again once the screen has closed
				(void)apps::stepMenusInPlay(*menus, **game, f == 0 ? press(k) : input::Actions{}, {}, errors);
		}
		PT_CHECK(errors.empty() && !menus->phrase() && !(*game)->scripts().screen);
		PT_CHECK(!(*game)->closePhrase(std::nullopt));  // closed already
		auto out = (*game)->saveBytes();
		auto back = out ? formats::readSave(*out) : std::unexpected(out.error());
		PT_CHECK(back.has_value());
		const auto v = script::variable((*game)->scripts(), kVariable);
		PT_CHECK(v.has_value());
		for (std::size_t i = 0; i < chosen.size(); ++i) {
			chosen[i] = script::variable((*game)->scripts(), i == 0 ? kWord1 : kWord2).value_or(0);
		}
		if (!back || !v)
			return std::nullopt;
		return std::pair{*back, *v};
	};
	using input::Action;
	if (const auto quit = served({Action::Cancel, Action::Up, Action::Confirm})) {
		PT_CHECK(quit->second == 0 && quit->first.phrase == s.phrase && quit->first.greetingsUnlocked == 0x3F);
	}
	// STATUS's third word in the first slot, then CONFIRM and YES to its question.
	if (const auto kept = served({Action::Confirm, Action::Down, Action::Right, Action::Confirm, Action::Down,
								  Action::Confirm, Action::Down, Action::Confirm, Action::Confirm})) {
		PT_CHECK(kept->second == 1 && kept->first.phrase[2] == kThirdStatus);
		PT_CHECK(kept->first.phrase[3] == apps::kNoPhraseWord && kept->first.trendyUnlocked == 1);
	}
	// Right turns the sentence; five turns on is one without slots, where A goes to CONFIRM and no word is kept
	// (script_phrase_screen.py).
	if (const auto turned = served({Action::Right, Action::Down, Action::Confirm, Action::Confirm})) {
		PT_CHECK((turned->first.phrase == std::array<std::uint16_t, 4>{4, 1, kFirstWord, apps::kNoPhraseWord}));
	}
	if (const auto bare = served({Action::Right, Action::Right, Action::Right, Action::Right, Action::Right,
								  Action::Confirm, Action::Confirm, Action::Confirm})) {
		PT_CHECK((bare->first.phrase == std::array<std::uint16_t, 4>{4, 5, apps::kNoPhraseWord, apps::kNoPhraseWord}));
	}
	// 580's two words: STATUS's third, then Right and TRAINER's first in the second slot, CONFIRM and YES. The
	// variables hold them, V 1, and the save's phrase is as it was.
	const std::vector<Action> third{Action::Confirm, Action::Down, Action::Right, Action::Confirm, Action::Down,
									Action::Confirm};
	std::vector<Action> two = third;
	two.insert(two.end(), {Action::Right, Action::Confirm, Action::Down, Action::Right, Action::Right, Action::Confirm,
						   Action::Confirm, Action::Down, Action::Confirm, Action::Confirm});
	if (const auto words = served(two, script::Screen::PhraseWords)) {
		PT_CHECK(words->second == 1 && words->first.phrase == s.phrase && chosen[0] == kThirdStatus);
		PT_CHECK(chosen[1] != 0 && chosen[1] != apps::kNoPhraseWord && chosen[1] != kThirdStatus);
	}
	// 579's one word: CONFIRM with it empty asks whether to quit, and YES leaves V 0.
	if (const auto none = served({Action::Down, Action::Confirm, Action::Up, Action::Confirm},
								 script::Screen::PhraseWord)) {
		PT_CHECK(none->second == 0);
	}
}

// 299's autograph screen served from a save by the PC's pen: a stroke with Confirm held, DONE by Menu, the pen to YES
// and Confirm. The save written after holds the canvas as the signature, and record 0x72 counts one; the game's
// state keeps it.
void autographServed(const rom::Image &image, const apps::PlayOptions &base) {
	auto blank = formats::readSave(blankChip());
	PT_CHECK(blank.has_value());
	if (!blank)
		return;
	formats::Save s = *blank;
	s.zone = 342;
	s.x = 115;
	s.y = 854;
	s.name.fill(0xFFFF);
	auto file = formats::writeSave(blankChip(), s);
	auto save = file ? formats::readSave(*file) : blank;
	PT_CHECK(file && save);
	if (!file || !save)
		return;
	const fs::Tree tree(image);
	auto menus = apps::FieldMenus::create(tree);
	apps::PlayOptions o = base;
	PT_CHECK(apps::startFromSave(*save, o).has_value());
	o.saveFile = *file;
	o.scripts.screen = script::Screen::Autograph;
	auto game = apps::Game::create(image, o);
	PT_CHECK(menus && game);
	if (!menus || !game)
		return;
	const auto actions = [](std::initializer_list<input::Action> list) {
		input::Actions out;
		for (const input::Action a : list)
			out.set(static_cast<std::size_t>(a));
		return out;
	};
	using input::Action;
	std::vector<std::string> errors;
	const auto frames = [&](int n, const input::Actions &pressed, const input::Actions &held) {
		for (int f = 0; f < n; ++f)
			(void)apps::stepMenusInPlay(*menus, **game, f == 0 ? pressed : input::Actions{}, held, errors);
	};
	frames(1, {}, {});
	PT_CHECK(menus->autograph().has_value());
	frames(static_cast<int>(apps::kAutographOpenFrames), {}, {});
	frames(10, {}, actions({Action::Right, Action::Confirm}));  // a stroke 20 pixels long
	frames(1, {}, {});
	frames(80, actions({Action::Menu}), {});  // DONE, and entry 10 printed
	PT_CHECK(menus->autograph() && menus->autograph()->stage == apps::AutographStage::Asking);
	frames(20, {}, actions({Action::Up}));     // the pen from (148, 104) to YES at (224, 64)
	frames(38, {}, actions({Action::Right}));
	frames(2, {}, actions({Action::Confirm}));
	frames(80, {}, {});
	PT_CHECK(errors.empty() && !menus->autograph() && !(*game)->scripts().screen);
	PT_CHECK((*game)->scripts().records[0x72] == 1);
	auto out = (*game)->saveBytes();
	auto back = out ? formats::readSave(*out) : std::unexpected(out.error());
	PT_CHECK(back.has_value());
	if (!back)
		return;
	const auto signature = std::span(back->cardCase).subspan(formats::signatureAt, formats::signatureBytes);
	PT_CHECK(std::ranges::count_if(signature, [](std::uint8_t b) { return b != 0; }) > 0);
	// The game's state keeps the signature: saved again after a load, the same.
	auto again = apps::Game::create(image, o);
	PT_CHECK(again && (*again)->load((*game)->save()).has_value());
	auto out2 = again ? (*again)->saveBytes() : std::unexpected(rom::Error{"no game"});
	PT_CHECK(out2 && out && *out2 == *out);
}

// Oreburgh's trade from a save, then saved: friendship read from the save (A +0x0C), and the traded Pokémon's entry as
// trade.md, The swap, has it.
void oreburghTradeSaved(const rom::Image &image, const apps::PlayOptions &base) {
	auto blank = formats::readSave(blankChip());
	PT_CHECK(blank.has_value());
	if (!blank)
		return;
	formats::Save s = *blank;
	s.zone = 54;
	s.x = 11;
	s.y = 8;
	s.facing = 0;  // up, at the trader
	s.name.fill(0xFFFF);
	s.trainerId = 0xC8CE7175;
	formats::PartyMember m;
	m.personality = 0x8F5A81AF;
	m.section(0)[0] = 66;  // Machop, the species trade 0 wants
	for (std::size_t i = 0; i < 4; ++i)
		m.section(0)[4 + i] = static_cast<std::uint8_t>(0xC8CE7175u >> 8 * i);
	m.section(0)[0x0C] = 123;  // friendship
	m.section(1)[0] = 2;
	m.section(1)[8] = 25;
	m.battle[4] = 12;
	m.battle[6] = 36;
	m.battle[8] = 36;
	s.party = {m};
	auto file = formats::writeSave(blankChip(), s);
	auto save = file ? formats::readSave(*file) : std::unexpected(file.error());
	PT_CHECK(save.has_value());
	if (!save)
		return;
	apps::PlayOptions options = base;
	PT_CHECK(apps::startFromSave(*save, options).has_value() && options.party.size() == 1 &&
			 options.party[0].friendship == 123);
	options.saveFile = *file;
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made)
		return;
	apps::Game &g = **made;
	PT_CHECK(g.step({}, true).has_value() && g.state().talking.has_value());
	for (int k = 0; k < 6000 && !g.scripts().contexts.empty(); ++k) {
		if (g.scripts().partyScreen) {
			PT_CHECK(g.choosePartyMember(0).has_value());
		}
		PT_CHECK(g.step({}, k % 8 == 0).has_value());
	}
	PT_CHECK(g.wild().party.size() == 1 && g.wild().party[0].species == 63 && g.wild().traded.size() == 1);
	auto written = g.saveBytes();
	auto back = written ? formats::readSave(*written) : std::unexpected(written.error());
	PT_CHECK(back && back->party.size() == 1);
	if (!back || back->party.empty()) {
		std::fprintf(stderr, "play_test: %s\n", back ? "no party" : back.error().message.c_str());
		return;
	}
	const formats::PartyMember &e = back->party[0];
	const sim::trade::Traded &t = g.wild().traded[0];
	const auto u16 = [](const std::array<std::uint8_t, 32> &sec, std::size_t at) {
		return static_cast<std::uint16_t>(sec[at] | sec[at + 1] << 8);
	};
	PT_CHECK(e.species() == 63 && e.personality == t.personality && e.level() == 12);
	PT_CHECK(u16(e.section(0), 2) == g.wild().party[0].item && e.section(0)[0x0F] == t.language);
	PT_CHECK(e.section(0)[0x0C] == g.wild().party[0].friendship);
	PT_CHECK(std::ranges::equal(std::span(e.section(0)).subspan(0x16, 5), t.contest));
	PT_CHECK((e.section(1)[0x13] & 0x80) != 0 && u16(e.section(1), 0x1E) == sim::trade::kMetPlace);
	PT_CHECK(e.nickname() == g.wild().party[0].nickname);
	for (std::size_t i = 0; i < t.trainerName.size(); ++i)
		PT_CHECK(u16(e.section(3), 2 * i) == t.trainerName[i]);
	PT_CHECK(u16(e.section(3), 0x18) == sim::trade::kMetPlace && e.section(3)[0x1B] == 4 && e.section(3)[0x1D] == 0);
	PT_CHECK(e.section(3)[0x1C] == ((t.level & 0x7F) | (t.trainerGender ? 0x80 : 0)) && t.trainerGender == 1);
}

// 548's screen closed by play (script-commands/500-599.md, Command 548): a slot takes the move with its PP and loses
// its PP Ups, and 549 would give 0; none changes nothing; a slot past four is refused.
void moveLearnClosed(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kTackle = 33, kSwordsDance = 14;
	constexpr std::uint8_t kSwordsDancePp = 30, kPpUps = 2;
	constexpr std::size_t kPpUpsAt = 0x0C;
	auto blank = formats::readSave(blankChip());
	PT_CHECK(blank.has_value());
	if (!blank)
		return;
	formats::Save s = *blank;
	s.zone = 342;
	s.x = 115;
	s.y = 854;
	s.trainerId = 0xC8CE7175;
	formats::PartyMember m;
	m.personality = 0x8F5A81AF;
	m.section(0)[0] = 387 & 0xFF;
	m.section(0)[1] = 387 >> 8;
	for (std::size_t i = 0; i < 4; ++i)
		m.section(0)[4 + i] = static_cast<std::uint8_t>(0xC8CE7175u >> 8 * i);
	m.section(1)[0] = kTackle;
	m.section(1)[kPpUpsAt + 1] = kPpUps;
	m.battle[4] = 6;
	m.battle[6] = m.battle[8] = 20;
	s.party = {m};
	auto file = formats::writeSave(blankChip(), s);
	auto save = file ? formats::readSave(*file) : blank;
	PT_CHECK(file && save);
	if (!file || !save)
		return;
	const auto closed = [&](std::optional<std::uint8_t> slot) -> std::optional<formats::PartyMember> {
		apps::PlayOptions o = base;
		PT_CHECK(apps::startFromSave(*save, o).has_value());
		o.saveFile = *file;
		o.scripts.screen = script::Screen::MoveLearn;
		o.scripts.screenWords = {0, kSwordsDance};
		auto game = apps::Game::create(image, o);
		PT_CHECK(game.has_value());
		if (!game)
			return std::nullopt;
		const auto learnt = slot ? std::optional(apps::MoveLearnt{*slot, kSwordsDance}) : std::nullopt;
		PT_CHECK(!(*game)->closeMoveLearn(apps::MoveLearnt{4, kSwordsDance}));
		PT_CHECK(!(*game)->closeMoveLearn(apps::MoveLearnt{0, kSwordsDance + 1}));  // not the move offered
		PT_CHECK((*game)->closeMoveLearn(learnt).has_value() && !(*game)->scripts().screen);
		PT_CHECK(!(*game)->closeMoveLearn(learnt));  // closed already
		PT_CHECK((*game)->scripts().screenWords[1] == (slot ? script::kMoveLearnt : kSwordsDance));
		auto out = (*game)->saveBytes();
		auto back = out ? formats::readSave(*out) : std::unexpected(out.error());
		PT_CHECK(back && back->party.size() == 1);
		if (!back || back->party.empty())
			return std::nullopt;
		return back->party[0];
	};
	if (const auto learnt = closed(1)) {
		PT_CHECK(learnt->move(0) == kTackle && learnt->move(1) == kSwordsDance && learnt->pp(1) == kSwordsDancePp);
		PT_CHECK(learnt->section(1)[kPpUpsAt + 1] == 0);
	}
	if (const auto kept = closed(std::nullopt)) {
		PT_CHECK(kept->move(1) == 0 && kept->section(1)[kPpUpsAt + 1] == kPpUps);
	}
	// Served by the field menus: A picks the move, A answers YES, A ends "learned"; the screen fades out and play
	// writes the move into the first empty slot.
	const fs::Tree tree(image);
	auto menus = apps::FieldMenus::create(tree);
	apps::PlayOptions o = base;
	PT_CHECK(apps::startFromSave(*save, o).has_value());
	o.saveFile = *file;
	o.scripts.screen = script::Screen::MoveLearn;
	o.scripts.screenWords = {0, kSwordsDance};
	auto game = apps::Game::create(image, o);
	PT_CHECK(menus && game);
	if (!menus || !game)
		return;
	input::Actions confirm;
	confirm.set(static_cast<std::size_t>(input::Action::Confirm));
	std::vector<std::string> errors;
	const auto frames = [&](int n, const input::Actions &pressed) {
		for (int f = 0; f < n; ++f)
			(void)apps::stepMenusInPlay(*menus, **game, f == 0 ? pressed : input::Actions{}, input::Actions{}, errors);
	};
	frames(1, {});
	PT_CHECK(menus->moveLearn().has_value());
	// Each press once the screen takes it: the list, YES/NO, the page wait.
	const auto pressWhen = [&](auto ready) {
		for (int f = 0; f < 1000 && menus->moveLearn() && !ready(*menus->moveLearn()); ++f)
			frames(1, {});
		frames(1, confirm);
	};
	constexpr std::uint32_t kFadedIn = 60;  // the list takes keys from frame 47
	pressWhen([](const apps::MoveLearnScreen &l) { return l.frame() > kFadedIn; });
	pressWhen([](const apps::MoveLearnScreen &l) { return l.answerCursor().has_value(); });
	pressWhen([](const apps::MoveLearnScreen &l) { return l.waiting(); });
	frames(60, {});
	PT_CHECK(errors.empty() && !menus->moveLearn() && !(*game)->scripts().screen);
	PT_CHECK((*game)->scripts().screenWords[1] == script::kMoveLearnt);
	PT_CHECK((*game)->wild().party.size() == 1 && (*game)->wild().party[0].moves[1] == kSwordsDance);
}

}  // namespace pt::play_test
