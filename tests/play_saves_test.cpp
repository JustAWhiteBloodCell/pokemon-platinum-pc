// Play from a save and into one: the save's state read, the game's state written back, and a catch saved.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <numbers>
#include <optional>
#include <sstream>
#include <set>
#include <string>
#include <vector>

#include "apps/field_menu.h"
#include "apps/play.h"
#include "apps/poketch_view.h"
#include "apps/pocket_screen_menu.h"
#include "apps/swirl_screen.h"
#include "assets/zone_people.h"
#include "rom_fixture.h"
#include "sim/eggs.h"

using namespace pt;
#include "play.h"

using namespace pt;

namespace pt::play_test {

// A battery save's place, flags and variables start the game (docs/re/saves.md), people placed by them; the game's
// whole state saves and loads.
void fromSave(const rom::Image &image, const apps::PlayOptions &base) {
	formats::Save save;
	save.zone = 342;  // Route 201
	save.x = 115;
	save.y = 854;
	save.facing = 3;
	for (const std::size_t flag : {370u, 376u, 377u, 381u}) {  // as the game sets them on the route (looks.md)
		save.flags[flag / 8] = static_cast<std::uint8_t>(save.flags[flag / 8] | 1 << flag % 8);
	}
	save.variables[0x20] = 97;  // look 101's
	save.name.fill(0xFFFF);
	save.name[0] = 0x12C;
	save.gender = 1;
	save.trainerId = 0xC8CE7175;
	save.pockets[1] = {{17, 3}};
	save.specialSlot[0] = 6;  // a slot as 754 leaves it, but tag 6 (script-commands/700-799.md, Command 754)
	save.coins = 777;  // block 0 + 0x24 (script-commands/600-699.md, Commands 678, 681, 680 and 640)
	apps::PlayOptions options = base;
	PT_CHECK(apps::startFromSave(save, options).has_value());
	PT_CHECK(options.scripts.specialSlot && *options.scripts.specialSlot == save.specialSlot);
	PT_CHECK(options.scripts.coins == 777);
	options.scripts.seenSpecies = {25, 493};  // as 794 leaves them (script-commands/700-799.md, Command 794)
	PT_CHECK(options.zone == 342 && options.at == (std::array<std::int32_t, 2>{115, 854}) &&
			 options.facing == sim::Facing::Right && options.scripts.saved[0x20] == 97 && options.playerName == save.name &&
			 options.scripts.gender == 1);
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	PT_CHECK((*game)->scripts().coins == 777);
	PT_CHECK((*game)->wild().trainerId == 0xC8CE7175 && (*game)->wild().bag[1].size() == 1 && (*game)->wild().bag[1][0].count == 3);
	const auto &s = (*game)->state();
	PT_CHECK(s.zone == 342 && s.x == 115 && s.z == 854 && s.facing == sim::Facing::Right);
	const auto has = [](const sim::FieldState &state, std::uint16_t id, std::uint16_t look) {
		return std::ranges::any_of(state.people, [&](const sim::Person &p) { return p.id == id && p.look == look; });
	};
	PT_CHECK(!s.people.empty() && !has(s, 6, 97) && !has(s, 2, 148));  // hidden by flags 377 and 370
	// 794's species go in the Pokédex's seen bits at the next step, and leave the scripts.
	PT_CHECK((*game)->step({}).has_value() && (*game)->scripts().seenSpecies.empty());
	PT_CHECK((*game)->wild().dexSeen[24 / 8] >> 24 % 8 & 1 && (*game)->wild().dexSeen[492 / 8] >> 492 % 8 & 1);
	PT_CHECK(!((*game)->wild().dexSeen[23 / 8] >> 23 % 8 & 1));
	options.scripts.seenSpecies.clear();

	save.flags[377 / 8] = static_cast<std::uint8_t>(save.flags[377 / 8] & ~(1 << 377 % 8));
	PT_CHECK(apps::startFromSave(save, options).has_value());
	auto shown = apps::Game::create(image, options);
	PT_CHECK(shown && has((*shown)->state(), 6, 97) && !has((*shown)->state(), 2, 148));  // look 101 as 0x4020's

	// The whole state back, the scripts' and the options word with it; cut bytes are refused and change nothing.
	(*shown)->setOptions(0x0C02);  // fast, frame 3
	const std::vector<std::uint8_t> bytes = (*shown)->save();
	PT_CHECK((*shown)->step({.dx = -1}).has_value() && (*shown)->step({.dx = -1}).has_value());
	PT_CHECK((*shown)->load(bytes).has_value() && (*shown)->save() == bytes);
	PT_CHECK((*shown)->scripts().saved[0x20] == 97 && (*shown)->scripts().flags == save.flags);
	PT_CHECK((*game)->load(bytes).has_value() && (*game)->save() == bytes);  // into another game, flags and all
	PT_CHECK((*game)->scripts().options == 0x0C02 && (*game)->box().frame == 3);
	PT_CHECK(!(*game)->load(std::span(bytes).first(3)) && !(*game)->load(std::span(bytes).first(bytes.size() - 1)));
	std::vector<std::uint8_t> longer = bytes;
	longer[3] = 0xFF;  // the field's length past the end
	PT_CHECK(!(*game)->load(longer) && (*game)->save() == bytes);

	save.facing = 4;
	PT_CHECK(!apps::startFromSave(save, options));
	save.facing = 0;
	save.zone = 0x10000;
	PT_CHECK(!apps::startFromSave(save, options));
	save.zone = 0;
	save.watch[1] = 1;  // the Pokétch's section with an app byte the game never writes
	save.watch[3 + 5] = 2;
	PT_CHECK(!apps::startFromSave(save, options));
}

// Game::saveBytes: play's place, flags and party saved into the file play started from, read back as the game would.
void savesFromPlay(const rom::Image &image, const apps::PlayOptions &base) {
	auto blank = formats::readSave(blankChip());
	PT_CHECK(blank.has_value());
	if (!blank)
		return;
	formats::Save s = *blank;
	s.zone = 342;
	s.x = 115;
	s.y = 854;
	s.facing = 3;
	s.name.fill(0xFFFF);
	s.trainerId = 0xC8CE7175;
	s.money = 3000;
	s.playHours = 12;
	s.playMinutes = 59;
	s.playSeconds = 30;
	s.pockets[1] = {{17, 3}};
	formats::PartyMember m;
	m.personality = 0x8F5A81AF;
	m.section(0)[0] = 387 & 0xFF;
	m.section(0)[1] = 387 >> 8;
	for (std::size_t i = 0; i < 4; ++i)
		m.section(0)[4 + i] = static_cast<std::uint8_t>(0xC8CE7175u >> 8 * i);
	m.section(1)[0] = 33;
	m.section(1)[8] = 35;
	m.section(3)[0x1C] = 4;  // the ball: kept as it was
	constexpr std::uint8_t kOvergrow = 65, kFemaleBit = 0x02;
	m.section(0)[0x0D] = kOvergrow;  // the ability, read and written back
	m.section(1)[0x18] = kFemaleBit;  // below the form's bits: kept
	m.battle[4] = 6;
	m.battle[6] = 20;
	m.battle[8] = 23;
	for (std::size_t i = 0; i < 5; ++i)
		m.battle[0x0A + 2 * i] = static_cast<std::uint8_t>(std::array{14, 13, 9, 11, 13}[i]);
	s.party = {m};
	s.pockets[2] = {{1, 2}};  // two Master Balls
	s.runningShoes = 1;  // kept through Continue and saving (300-399.md, Commands 345 and 346)
	s.dexGiven = 1;  // the Pokédex, in the national order, carried through (O78)
	s.dexGenders = 1;  // and its gender page (556)
	s.dexLanguages = 1;  // and the other languages' entries (555)
	s.phraseWallpapers = 0x05;  // 585's wallpapers, kept for the scripts and written back
	s.giftPhrase = 1;  // 684's mark
	s.stoneWord = {0x12B, 0xFFFF};  // 625's word, kept for the scripts and written back
	script::watch::Watch watch;  // the Pokétch, section 5: kept for the scripts and written back
	watch.given = true;
	script::watch::add(watch, script::watch::App::Pedometer);
	watch.steps = 1234;
	script::watch::writeSection(watch, s.watch);
	s.groups[3].group = {0x12C, 0xFFFF};  // 541's records, kept for the scripts and written back
	s.dexNational = 1;
	s.profileMark = true;
	s.options = 0x0402;  // fast text, frame 1
	std::array<std::uint32_t, formats::recordCount> records{};
	records[script::kScoreRecord] = 40;
	records[5] = 7;
	records[0x50] = 9;
	auto sealed = formats::writeRecords(std::array<std::uint8_t, formats::recordsBytes>{}, records);
	PT_CHECK(sealed.has_value());
	if (sealed)
		s.records = *sealed;
	s.accessories[3] = 2;
	s.backdrops.fill(script::kBackdropNotOwned);
	s.backdrops[4] = 0;
	s.frontier[4] = 100;  // kept
	s.frontier[0x0B] = 5;  // the Factory's last streak for A 0 and B 0: cleared by 709
	s.frontier[0x23] = 9;  // the Hall's last streak for A 0: cleared by 721
	s.factoryBits = s.hallBits = s.castleBits = 0xFF;
	s.frontier[0x4B] = 7;  // the Castle's + 5 for A 0: made 1 by 725
	auto file = formats::writeSave(blankChip(), s);
	PT_CHECK(file.has_value());
	auto save = file ? formats::readSave(*file) : blank;
	PT_CHECK(save && save->party.size() == 1);
	if (!file || !save)
		return;
	apps::PlayOptions options = base;
	PT_CHECK(!(*apps::Game::create(image, options))->saveBytes());  // a new game: nothing to save into
	PT_CHECK((*apps::Game::create(image, options))->scripts().coins == 0);  // and no coins
	// A new game runs script 9600 first: flag 497 (the first floor's person) and the variables it sets, 0x403C and
	// 0x4041 from three field draws (new-game.md, Script 9600; tools/harness/script_field_draws.py).
	{
		apps::PlayOptions fresh = base;
		fresh.newGame = true;
		fresh.fieldSeed = 0x1234;
		auto game = apps::Game::create(image, fresh);
		PT_CHECK(game.has_value());
		if (game) {
			const script::ScriptState &ss = (*game)->scripts();
			std::uint32_t seed = 0x1234;
			std::array<std::uint16_t, 3> d{};
			for (std::uint16_t &v : d) {
				seed = seed * 0x41C64E6Du + 0x6073u;
				v = static_cast<std::uint16_t>(seed >> 16);
			}
			PT_CHECK(script::flag(ss, 497) == true && script::flag(ss, 371) == true && script::flag(ss, 370) == false);
			PT_CHECK(script::variable(ss, 0x4070) == 1 && script::variable(ss, 0x4093) == 1 &&
					 script::variable(ss, 0x4040) == 9 && script::variable(ss, 0x4035) == 0x8200);
			PT_CHECK(script::variable(ss, 0x403C) == d[1] && script::variable(ss, 0x403D) == 0 &&
					 script::variable(ss, 0x4041) == d[2] % 98 + 2);
			PT_CHECK((*game)->scriptError().empty());
		}
		PT_CHECK(script::flag((*apps::Game::create(image, options))->scripts(), 497) == false);
	}
	// Sandgem's Pokémon Center (zone 419), whose entry runs 574 mode 1 (script 10200): a new game has no gift waiting,
	// and the zone starts with no script error.
	{
		apps::PlayOptions center = base;
		center.zone = 419;
		center.at = std::array<std::int32_t, 2>{7, 11};
		auto game = apps::Game::create(image, center);
		PT_CHECK(game.has_value() && (*game)->scriptError().empty());
		if (!game) {
			std::printf("play_test: zone 419: %s\n", game.error().message.c_str());
		}
		sim::bag::Bag bag;
		const std::array<std::uint8_t, 18> pockets{};
		formats::Save waiting;
		waiting.giftType = 3;
		waiting.giftItem = 17;
		const auto item = apps::mysteryGiftOf(&waiting, bag, pockets);
		PT_CHECK(item && item->type == 3 && item->receivable && item->receivedBank == 379 && item->receivedEntry == 9 &&
				 item->failedEntry == 5);
		PT_CHECK(apps::mysteryGiftOf(nullptr, bag, pockets) == std::optional<script::MysteryGift>{script::MysteryGift{}});
		waiting.giftType = 7;
		PT_CHECK(!apps::mysteryGiftOf(&waiting, bag, pockets));
	}
	// With PT_NEWGAME (the directory of tools/harness/script_new_game.py's dumps), every flag and variable 9600 sets in
	// the game, from the game's field generator, against ours.
	if (const char *dumps = std::getenv("PT_NEWGAME")) {
		constexpr std::size_t kVarBytes = 0x240, kFlagBytes = 0x16C;
		constexpr std::uint16_t kFirstVar = 0x4000;
		const auto read = [&](const char *name) {
			std::ifstream in(std::string(dumps) + "/newgame9600." + name, std::ios::binary);
			return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {});
		};
		const auto before = read("before"), after = read("after"), seed = read("seed");
		PT_CHECK(before.size() == kVarBytes + kFlagBytes && after.size() == before.size() && seed.size() == 4);
		if (before.size() == kVarBytes + kFlagBytes && after.size() == before.size() && seed.size() == 4) {
			apps::PlayOptions fresh = base;
			fresh.newGame = true;
			fresh.fieldSeed = std::uint32_t{seed[0]} | std::uint32_t{seed[1]} << 8 | std::uint32_t{seed[2]} << 16 | std::uint32_t{seed[3]} << 24;
			auto game = apps::Game::create(image, fresh);
			fresh.newGame = false;
			auto plain = apps::Game::create(image, fresh);  // what the test's options set without 9600
			PT_CHECK(game.has_value() && plain.has_value());
			std::size_t differ = 0, set = 0;
			for (std::size_t n = 0; game && n < kFlagBytes * 8; ++n) {
				const auto bit = [&](const std::vector<std::uint8_t> &b) { return (b[kVarBytes + n / 8] >> n % 8 & 1) != 0; };
				const bool want = bit(after) && !bit(before);
				set += want;
				if (script::flag((*game)->scripts(), static_cast<std::uint16_t>(n)).value_or(!want) != want) {
					++differ;
					std::printf("play_test: flag %zu differs from the game's\n", n);
				}
			}
			for (std::size_t i = 0; game && i < kVarBytes; i += 2) {
				const auto id = static_cast<std::uint16_t>(kFirstVar + i / 2);
				const auto theirs = static_cast<std::uint16_t>(after[i] | after[i + 1] << 8);
				const auto want = theirs != 0 || !plain ? theirs : script::variable((*plain)->scripts(), id).value_or(0);
				if (const auto ours = script::variable((*game)->scripts(), id); ours != want) {
					++differ;
					std::printf("play_test: variable %#x is %d, the game's %u\n", id, ours ? int{*ours} : -1, want);
				}
			}
			std::printf("play_test: the game's new-game dumps: %zu flags set by 9600, %zu flags and variables differ\n",
						set, differ);
			PT_CHECK(set == 112 && differ == 0);
		}
	}
	PT_CHECK(apps::startFromSave(*save, options).has_value());
	PT_CHECK(options.scripts.dexGiven && options.scripts.section7Mark == 1 && options.scripts.profileMark);
	PT_CHECK(options.scripts.dexGenders && options.scripts.dexLanguages && options.scripts.runningShoes);
	PT_CHECK(options.scripts.options == 0x0402);
	PT_CHECK(options.scripts.score == 40 && options.scripts.records[5] == 7 && options.scripts.records[0x50] == 9);
	PT_CHECK(options.scripts.accessories[3] == 2 && options.scripts.backdrops[4] == 0 && options.scripts.backdrops[0] == 0x12);
	options.scripts.score = 41;  // as 608 would leave it
	options.scripts.dayNumber = 0x282055AA;  // as a new day would (sim::daily)
	options.scripts.chatter.assign(script::kChatterBytes, 0x5A);  // as 92 would
	// As 709 0 0 and 721 0 would leave them (script-commands/700-799.md, Commands 709 and 721).
	options.scripts.frontierClears.records[0x0B / 8] = 1 << 0x0B % 8;
	options.scripts.frontierClears.records[0x23 / 8] = 1 << 0x23 % 8;
	options.scripts.frontierClears.factory = options.scripts.frontierClears.hall = 1;
	options.scripts.frontierClears.ones[0x4B / 8] = 1 << 0x4B % 8;  // and part of 725 0
	options.scripts.frontierClears.castle = 1;
	options.scripts.records[5] = 8;
	options.scripts.accessories[3] = 3;
	options.scripts.backdrops[0] = 1;
	options.saveFile = *file;
	constexpr std::uint16_t kRepel = 79;
	options.party[0].item = kRepel;  // as GIVE would leave it: the entry's A + 2 (saves.md, Party entry)
	PT_CHECK(options.party[0].ability == kOvergrow && options.party[0].form == 0);
	constexpr std::uint8_t kForm = 3;
	options.party[0].form = kForm;  // as a form change would leave it: B + 0x18 bits 3-7 (saves.md, Forms)
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game)
		return;
	PT_CHECK((*game)->startSave() && (*game)->startSave()->money == 3000);
	PT_CHECK((*game)->frontier()[0x0B] == 0 && (*game)->frontier()[0x23] == 0 && (*game)->frontier()[4] == 100);
	PT_CHECK((*game)->box().frame == 1);
	for (int i = 0; i < 40; ++i)
		PT_CHECK((*game)->step({.dx = static_cast<std::int8_t>(i < 8 ? -1 : 0)}).has_value());
	const sim::FieldState &field = (*game)->state();
	PT_CHECK(field.x != 115 || field.facing != sim::Facing::Right);
	for (int i = 0; i < 5983; ++i)  // 100 s of play (saves.md, Play time)
		(*game)->countFrame();
	auto out = (*game)->saveBytes();
	PT_CHECK(out.has_value());
	auto back = out ? formats::readSave(*out) : save;
	PT_CHECK(back && back->halves[0] != save->halves[0] && back->zone == 342 && back->x == field.x && back->y == field.z &&
	         back->facing == static_cast<std::uint32_t>(field.facing) && back->flags == (*game)->scripts().flags &&
	         back->money == 3000 && back->pockets[1] == save->pockets[1] && back->party.size() == 1);
	PT_CHECK(back && back->playHours == 13 && back->playMinutes == 1 && back->playSeconds == 10);
	PT_CHECK(back && back->frontier[0x0B] == 0 && back->frontier[0x23] == 0 && back->frontier[4] == 100);
	PT_CHECK(back && back->factoryBits == 0xFE && back->hallBits == 0xFE && back->castleBits == 0xFE);
	PT_CHECK(back && back->frontier[0x4B] == 1);
	PT_CHECK(back && back->dexGiven == 1 && back->dexNational == 1 && back->profileMark && back->options == 0x0402);
	PT_CHECK(back && back->dexGenders == 1 && back->dexLanguages == 1 && back->runningShoes == 1);
	PT_CHECK(back && back->swarmWord == 0x282055AA && back->dayWord == 0x282055AA);
	PT_CHECK((*game)->scripts().phraseWallpapers == std::optional<std::uint8_t>(0x05) && (*game)->scripts().giftPhrase);
	PT_CHECK(back && back->phraseWallpapers == 0x05 && back->giftPhrase == 1);
	PT_CHECK((*game)->scripts().stoneWord == std::optional(s.stoneWord) && back && back->stoneWord == s.stoneWord);
	// The pedometer counted each step walked: west from x 115 (docs/design/poketch.md, The simulation).
	watch.steps += 115 - static_cast<std::uint32_t>(field.x);
	PT_CHECK(watch.steps > 1234);
	PT_CHECK((*game)->scripts().watch == watch && back && script::watch::readSection(back->watch) == watch);
	PT_CHECK((*game)->scripts().groups && (*(*game)->scripts().groups)[3].group[0] == 0x12C);
	PT_CHECK(back && back->groups[3].group[0] == 0x12C && back->groups == s.groups);
	PT_CHECK(back && (*game)->scripts().coins == back->coins);
	PT_CHECK(back && back->chatter == std::vector<std::uint8_t>(script::kChatterBytes, 0x5A));
	if (back) {
		auto kept = formats::readRecords(back->records);
		PT_CHECK(kept && (*kept)[script::kScoreRecord] == 41 && (*kept)[5] == 8 && (*kept)[0x50] == 9);
		PT_CHECK(back->accessories[3] == 3 && back->backdrops[0] == 1 && back->backdrops[4] == 0);
	}
	// The Pokétch's panel in play (docs/design/poketch.md, The panel): Watch shows it, then gives it focus, the field
	// then standing; Next pages to the pedometer in the game's state; it shows the party by name; each coin toss
	// draws from the game's twister, which play saves.
	{
		const fs::Tree tree(image);
		auto view = apps::PoketchView::create(tree);
		PT_CHECK(view.has_value());
		if (view) {
			const auto press = [](input::Action a) { return input::Actions{}.set(static_cast<std::size_t>(a)); };
			PT_CHECK(!view->step(**game, press(input::Action::Watch), {}) && view->screen().shown);
			PT_CHECK(view->step(**game, press(input::Action::Watch), {}));
			PT_CHECK(view->step(**game, press(input::Action::WatchNext), {}));
			PT_CHECK((*game)->scripts().watch.shown == script::watch::App::Pedometer);
			const apps::PoketchText text = view->text(**game);
			PT_CHECK(text.party.size() == 1 && !text.party[0].name.empty() && text.appNames.size() >= script::watch::kApps);
			const std::vector<std::uint8_t> before = (*game)->save();
			(void)(*game)->watchDraw();
			PT_CHECK((*game)->save() != before);
			(*game)->changeWatch({.resetSteps = true});
			PT_CHECK((*game)->scripts().watch.steps == 0);
		}
	}
	PT_CHECK(back && back->fameEntries == 0);
	// 561's ribbon (script-commands/500-599.md, Commands 560, 561 and 563): kept by member at the next step, given to
	// 560 with the saved ones, and written by the save; 563 gets the effort values summed.
	{
		apps::PlayOptions given = options;
		given.scripts.ribbonsGiven = {script::RibbonGiven{0, 102}};
		auto g = apps::Game::create(image, given);
		PT_CHECK(g && (*g)->step({}).has_value() && (*g)->scripts().ribbonsGiven.empty());
		PT_CHECK(g && (*g)->scripts().ribbonsKept.size() == 1 && (*g)->scripts().ribbonsKept[0].field == 102);
		auto bytes = g ? (*g)->saveBytes() : std::unexpected(g.error());
		auto ribboned = bytes ? formats::readSave(*bytes) : std::unexpected(bytes.error());
		PT_CHECK(ribboned && ribboned->party.size() == 1 && (ribboned->party[0].section(1)[0x14 + 3] & 1) != 0);
		const std::vector<script::RibbonKept> kept{{0xABCD, 25}};
		std::vector<sim::battle::Battler> two(2);
		two[1].personality = 0xABCD;
		PT_CHECK((apps::partyRibbonWords(two, {}, kept) ==
				  std::vector<std::array<std::uint32_t, 3>>{{0, 0, 0}, {1, 0, 0}}));
	}
	// The trendy words come from section 34 for 637 and 639 (script-commands/600-699.md, Commands 637 and 639).
	PT_CHECK(save && apps::Game::create(image, options) &&
			 (*apps::Game::create(image, options))->scripts().trendyWords == save->trendyUnlocked);
	// The journal (saves.md, The journal): play starting from a save begins the day's page, and the last page's lines go
	// down with it; without the flag 460 sets, nothing changes.
	for (const bool given : {false, true}) {
		apps::PlayOptions kept = options;
		formats::JournalPage &old = kept.startSave->journal.front();
		old = {.year = 25, .month = 3, .weekday = 2, .day = 4, .zone = 9};
		old.deeds[0] = {.kind = 3};
		const formats::JournalPage was = old;
		PT_CHECK(script::setFlag(kept.scripts, script::kJournalFlag, given));
		auto g = apps::Game::create(image, kept);
		auto bytes = g ? (*g)->saveBytes() : std::unexpected(g.error());
		auto read = bytes ? formats::readSave(*bytes) : std::unexpected(bytes.error());
		PT_CHECK(read && read->journal[given ? 1 : 0] == was);
		if (read && given) {
			const formats::JournalPage &page = read->journal.front();
			PT_CHECK(page.year == kept.date[0] && page.month == kept.date[1] && page.day == kept.date[2]);
			PT_CHECK(page.deeds == decltype(page.deeds){});
		}
	}
	// The game clear's save adds the party to the Hall of Fame (script-commands/100-199.md, Command 176).
	{
		apps::PlayOptions cleared = options;
		cleared.scripts.screen = script::Screen::GameClear;
		cleared.scripts.firstClear = true;
		auto g = apps::Game::create(image, cleared);
		auto bytes = g ? (*g)->saveBytes() : std::unexpected(g.error());
		auto fame = bytes ? formats::readSave(*bytes) : std::unexpected(bytes.error());
		PT_CHECK(fame && fame->fameEntries == 1 && fame->party.size() == 1);
		// The entry's year counts from 2000, and a first clear keeps the clock's time; a later one leaves it.
		constexpr std::size_t kEntryDate = 0x168;
		PT_CHECK(g && bytes && rom::le16(*bytes, formats::fameAt[0] + kEntryDate) == cleared.date[0]);
		PT_CHECK(g && fame && fame->fameEntered == sim::clock::seconds((*g)->now()));
		cleared.scripts.firstClear = false;
		auto later = apps::Game::create(image, cleared);
		auto kept = later ? (*later)->saveBytes() : std::unexpected(later.error());
		auto second = kept ? formats::readSave(*kept) : std::unexpected(kept.error());
		PT_CHECK(second && second->fameEntered == cleared.startSave->fameEntered);
	}
	// pt_play's order at the game clear (pt_play_window.cpp): the frame 176 opens its screen is the field's step,
	// which asks for the save (serveAtOnce) and pt_play writes it then; the Hall of Fame and the credits take every
	// frame after it, so the field never steps again; after the credits the title reads that save for CONTINUE
	// (field-menus.md, The credits).
	{
		apps::PlayOptions cleared = options;
		cleared.scripts.screen = script::Screen::GameClear;
		cleared.scripts.screenFrames = 1;
		cleared.scripts.firstClear = true;
		cleared.scripts.saveAsked = true;  // as 176's frame left it
		const fs::Tree tree(image);
		auto g = apps::Game::create(image, cleared);
		auto menus = apps::FieldMenus::create(tree);
		PT_CHECK(g && menus && (*g)->scripts().saveAsked);
		auto written = g && menus ? (*g)->saveBytes() : std::unexpected(rom::Error{"no game"});
		PT_CHECK(written.has_value());
		if (written) {
			(*g)->saveFinished(*written);
			PT_CHECK(!(*g)->scripts().saveAsked);
			constexpr int kFameFrames = 2000, kFinShown = 16614, kFinFade = 84;
			std::vector<std::string> errors;
			for (int frames = 0; frames < kFameFrames + kFinShown + kFinFade && !menus->creditsEnded(); ++frames) {
				input::Actions pressed;
				// A every 30 frames ends the Hall of Fame once the party stands; FIN takes A from 16614 frames on.
				if (frames % 30 == 0) {
					pressed.set(static_cast<std::size_t>(input::Action::Confirm));
				}
				if (!apps::stepMenusInPlay(*menus, **g, pressed, pressed, errors)) {
					PT_CHECK(false);  // the field would step
					break;
				}
			}
			PT_CHECK(menus->creditsEnded() && errors.empty());
			auto read = formats::readSave(*written);
			apps::PlayOptions again;
			PT_CHECK(read && read->fameEntries == 1 && apps::startFromSave(*read, again).has_value());
			again.rules = options.rules;
			again.saveFile = *written;
			PT_CHECK(apps::Game::create(image, again).has_value());
		}
	}
	if (back && back->party.size() == 1) {
		const formats::PartyMember &p = back->party[0];
		PT_CHECK(p.species() == 387 && p.hp() == 20 && p.maxHp() == 23 && p.move(0) == 33 && p.pp(0) == 35 &&
		         p.section(3) == m.section(3));
		PT_CHECK(p.section(0)[2] == kRepel && p.section(0)[3] == 0);
		PT_CHECK(p.section(0)[0x0D] == kOvergrow && p.section(1)[0x18] == (kFemaleBit | kForm << 3));
		apps::PlayOptions again;
		PT_CHECK(apps::startFromSave(*back, again).has_value() && again.party.size() == 1 &&
		         again.party[0].item == kRepel && again.party[0].form == kForm);  // and read back for play and its battles
	}

	// A catch in the grass east of the start: its entry as the game builds it, in the party or, with six, a box.
	const auto catchAndSave = [&](std::size_t members) -> std::optional<formats::Save> {
		formats::Save with = s;
		with.party.assign(members, m);
		auto f = formats::writeSave(blankChip(), with);
		auto start = f ? formats::readSave(*f) : std::unexpected(f.error());
		apps::PlayOptions o = base;
		if (!start || !apps::startFromSave(*start, o))
			return std::nullopt;
		o.saveFile = *f;
		auto g = apps::Game::create(image, o);
		if (!g)
			return std::nullopt;
		// The people nearby draw from the field's generator too, so it is pinned at every update.
		for (int i = 0; i < 60 && !(*g)->battle(); ++i) {
			(*g)->pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u, .steps = 5});
			PT_CHECK((*g)->step({.dx = 1}));
		}
		PT_CHECK((*g)->battle().has_value());
		if (!(*g)->battle())
			return std::nullopt;
		auto t = (*g)->choose({.kind = sim::wild::Choice::Kind::Item, .item = 1});
		PT_CHECK(t && (*g)->wild().last == sim::wild::Outcome::Caught && (*g)->wild().caught.size() == 1);
		auto written = (*g)->saveBytes();
		PT_CHECK(written.has_value());
		if (!written) {
			std::fprintf(stderr, "%s\n", written.error().message.c_str());
			return std::nullopt;
		}
		auto r = formats::readSave(*written);
		return r ? std::optional{*r} : std::nullopt;
	};
	const auto checkCaught = [&](const formats::PartyMember &c, const formats::Save &r) {
		PT_CHECK(c.species() != 0 && c.trainerId() == 0xC8CE7175 && c.section(0)[0x0F] == 2 && c.section(2)[0x17] == 12);
		PT_CHECK(c.section(3)[0x18] == 16 && c.section(1)[0x1E] == 16);  // Route 201's place (saves.md)
		PT_CHECK(c.section(3)[0x1B] == 1 && c.section(3)[0x1D] == 2 && (c.section(3)[0x1C] & 0x7F) >= 2);
		PT_CHECK(c.nickname()[0] != 0 && std::ranges::count(c.nickname(), 0xFFFF) == 1);
		PT_CHECK((r.dexCaught[(c.species() - 1u) / 8] >> ((c.species() - 1u) % 8) & 1) == 1);
	};
	auto one = catchAndSave(1);
	PT_CHECK(one && one->party.size() == 2);
	if (one && one->party.size() == 2) {
		const formats::PartyMember &c = one->party[1];
		checkCaught(c, *one);
		PT_CHECK(c.level() == c.section(3)[0x1C] && c.hp() > 0 && c.hp() <= c.maxHp() && c.stat(0) > 0);
		PT_CHECK(c.battle[0x19] == 0x02 && c.battle[0x1A] == 0x0C);  // the empty mail's bytes as the game's
	}
	auto six = catchAndSave(6);
	PT_CHECK(six && six->party.size() == 6 && six->boxes[0].has_value());
	if (six && six->boxes[0])
		checkCaught(*six->boxes[0], *six);
	// An egg from 151 (script-commands/100-199.md, Command 151): its entry as the game builds it, and read back as an egg
	// (tools/harness/script_egg.py).
	{
		formats::Save with = s;
		with.party.assign(1, m);
		auto f = formats::writeSave(blankChip(), with);
		auto start = f ? formats::readSave(*f) : std::unexpected(f.error());
		apps::PlayOptions o = base;
		PT_CHECK(start && apps::startFromSave(*start, o));
		if (!f || !start)
			return;
		o.saveFile = *f;
		constexpr std::uint16_t kTogepi = 175, kCynthiasPlace = 2011, kFarAway = 3002;
		o.scripts.gift = script::Gift{kTogepi, 0, 0, kCynthiasPlace};
		auto g = apps::Game::create(image, o);
		PT_CHECK(g && (*g)->step({}) && (*g)->wild().party.size() == 2);
		if (!g || (*g)->wild().party.size() != 2)
			return;
		const sim::battle::Battler &given = (*g)->wild().party[1];
		PT_CHECK(given.egg && given.level == 1 && !sim::battle::able(given));
		auto written = (*g)->saveBytes();
		auto r = written ? formats::readSave(*written) : std::unexpected(written.error());
		PT_CHECK(r && r->party.size() == 2);
		if (!r || r->party.size() != 2)
			return;
		const formats::PartyMember &e = r->party[1];
		const auto u16At = [](const std::array<std::uint8_t, 32> &sec, std::size_t at) {
			return static_cast<std::uint16_t>(sec[at] | sec[at + 1] << 8);
		};
		PT_CHECK(e.species() == kTogepi && e.egg() && e.level() == 1 && e.section(0)[0x0C] == given.friendship);
		PT_CHECK(u16At(e.section(1), 0x1C) == kCynthiasPlace && u16At(e.section(1), 0x1E) == 0);
		PT_CHECK(u16At(e.section(3), 0x16) == kFarAway && u16At(e.section(3), 0x18) == 0);
		PT_CHECK(e.section(3)[0x13] == 0 && e.section(3)[0x14] == 0 && e.section(3)[0x15] == 0 && e.section(3)[0x11] != 0);
		PT_CHECK(e.section(3)[0x1B] == 4 && (e.section(3)[0x1C] & 0x7F) == 0 && e.section(3)[0x1D] == 0);
		PT_CHECK(e.nickname()[3] == 0xFFFF && e.nickname()[0] != 0);
		PT_CHECK((r->dexCaught[(kTogepi - 1u) / 8] >> ((kTogepi - 1u) % 8) & 1) == 0);
		apps::PlayOptions again = base;
		PT_CHECK(apps::startFromSave(*r, again) && again.party.size() == 2 && again.party[1].egg);
	}
}

// With PT_SAVE and PT_SAVE_OUT set: the player's save, a Master Ball given, a step east into the grass from where it
// stands and a catch, saved by play into PT_SAVE_OUT for the harness to load (saves.md, Saving from play). Before play
// starts, the score gains 3, record 5 gains 1, accessory 3 has 2 and backdrop 17 is got next, as scripts would leave
// them; the Battle Frontier's records 4, 0x0B, 0x23, 0x47 and 0x4B are 100, 5, 9, 3 and 7 and its four bytes of bits
// 0xFF in the save, and play saves 709 0 0's, 721 0's and 725 0's writes (script-commands/700-799.md, Commands 709 and
// 721, 725 and 732).
void playersSaveCatch(const rom::Image &image, const apps::PlayOptions &base) {
	const char *in = std::getenv("PT_SAVE");
	const char *out = std::getenv("PT_SAVE_OUT");
	if (!in || !out)
		return;
	std::ifstream file(in, std::ios::binary);
	const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	auto save = formats::readSave(bytes);
	PT_CHECK(save.has_value());
	if (!save) {
		std::fprintf(stderr, "play_test: PT_SAVE: %s\n", save.error().message.c_str());
		return;
	}
	save->pockets[2].push_back({1, 1});
	for (const auto &[id, value] : {std::pair{4, 100}, {0x0B, 5}, {0x23, 9}, {0x47, 3}, {0x4B, 7}}) {
		save->frontier[static_cast<std::size_t>(id)] = static_cast<std::uint16_t>(value);
	}
	save->factoryBits = save->hallBits = save->castleBits = save->arcadeBits = 0xFF;
	auto given = formats::writeSave(bytes, *save);
	auto start = given ? formats::readSave(*given) : std::unexpected(given.error());
	apps::PlayOptions o = base;
	PT_CHECK(start && apps::startFromSave(*start, o));
	if (!start)
		return;
	o.scripts.score += 3;
	++o.scripts.records[5];
	o.scripts.accessories[3] = 2;
	script::FrontierClears &clears = o.scripts.frontierClears;
	for (const int id : {0x0B, 0x0D, 0x23, 0x47, 0x48}) {
		clears.records[static_cast<std::size_t>(id / 8)] |= static_cast<std::uint8_t>(1 << id % 8);
	}
	for (const int id : {0x4B, 0x4C, 0x4D}) {
		clears.ones[static_cast<std::size_t>(id / 8)] |= static_cast<std::uint8_t>(1 << id % 8);
	}
	clears.factory = clears.hall = clears.castle = 1;
	o.scripts.backdrops[17] = static_cast<std::uint8_t>(
		std::ranges::count_if(o.scripts.backdrops, [](std::uint8_t b) { return b != script::kBackdropNotOwned; }));
	std::printf("play_test: score %u, record 5 %u, backdrop 17 %u\n", o.scripts.score, o.scripts.records[5],
	            o.scripts.backdrops[17]);
	o.saveFile = *given;
	auto g = apps::Game::create(image, o);
	PT_CHECK(g.has_value());
	if (!g)
		return;
	(*g)->pin({.field = 0x23C4E90Au, .battleSeed = 0x310CFF19u, .steps = 5});
	for (int i = 0; i < 60 && !(*g)->battle(); ++i)
		PT_CHECK((*g)->step({.dx = 1}));
	PT_CHECK((*g)->battle() && (*g)->choose({.kind = sim::wild::Choice::Kind::Item, .item = 1}));
	auto written = (*g)->saveBytes();
	PT_CHECK(written.has_value());
	if (!written)
		return;
	std::ofstream(out, std::ios::binary).write(reinterpret_cast<const char *>(written->data()),
	                                           static_cast<std::streamsize>(written->size()));
	std::printf("play_test: a catch of species %u saved into %s\n", (*g)->wild().party.back().species, out);
}

// A save made after the game clear (flag 0x966 set, the return point at the bed) continues at the return point, not
// in the League, with the flag cleared; without the flag it continues where it was saved (script-commands/100-199.md,
// Command 176).
void continuesAtReturn(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::size_t kContinueAtReturnFlag = 0x966;
	formats::Save save;
	save.zone = 187;  // the League's room of 176
	save.x = 8;
	save.y = 5;
	save.name.fill(0xFFFF);
	save.returnPoint = {415, formats::kNoWarp, 4, 6, 0};
	apps::PlayOptions kept = base;
	PT_CHECK(apps::startFromSave(save, kept).has_value() && kept.zone == 187 && !kept.enterAtStart);
	save.flags[kContinueAtReturnFlag / 8] |= static_cast<std::uint8_t>(1 << kContinueAtReturnFlag % 8);
	apps::PlayOptions options = base;
	PT_CHECK(apps::startFromSave(save, options).has_value());
	PT_CHECK(options.zone == 415 && options.at == (std::array<std::int32_t, 2>{4, 6}) &&
			 options.facing == sim::Facing::Up && options.enterAtStart);
	PT_CHECK(!(options.scripts.flags[kContinueAtReturnFlag / 8] >> kContinueAtReturnFlag % 8 & 1));
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (game) {
		const auto &s = (*game)->state();
		PT_CHECK(s.zone == 415 && s.x == 4 && s.z == 6);
	}
}

// How the player rides is in the save (saves.md, The location; tools/harness/script_ride_save.py): the Bicycle past the
// Cycling Road's guard, the water, and a save made without the word on the road's side of the guard, which play puts on
// the Bicycle again, so that it gets out.
void ridesFromSave(const rom::Image &image, const apps::PlayOptions &base) {
	constexpr std::uint16_t kGate = 80, kRoad = 350, kCity = 65, kTwinleaf = 411, kOnBike = 1, kOnWater = 2, kUnknown = 3;
	constexpr int kFrames = 1200;
	auto blank = formats::readSave(blankChip());
	PT_CHECK(blank.has_value());
	if (!blank)
		return;
	blank->name.fill(0xFFFF);
	const auto from = [&](const formats::Save &save) {
		apps::PlayOptions options = base;
		PT_CHECK(apps::startFromSave(save, options).has_value());
		options.saveFile = blankChip();
		auto game = apps::Game::create(image, options);
		PT_CHECK(game.has_value());
		return game ? std::move(*game) : nullptr;
	};
	const auto saved = [](apps::Game &game) {
		auto bytes = game.saveBytes();
		PT_CHECK(bytes.has_value());
		if (!bytes)
			std::printf("play_test: a ride saved: %s\n", bytes.error().message.c_str());
		auto read = bytes ? formats::readSave(*bytes) : std::unexpected(bytes.error());
		PT_CHECK(read.has_value());
		return read ? *read : formats::Save{};
	};
	const auto kept = [](const apps::Game &g) { return script::flag(g.scripts(), sim::kKeepBikeFlag).value_or(false); };
	const auto walk = [](apps::Game &g, std::int8_t dz, std::uint16_t zone) {
		int k = 0;
		for (; k < kFrames && g.state().zone != zone; ++k)
			PT_CHECK(g.step({.dz = dz}).has_value());
		return k;
	};

	formats::Save past = *blank;
	past.zone = kGate;
	past.x = 7;
	past.y = 12;
	past.facing = 1;
	past.ride = kOnBike;
	past.musicOverride = script::kBikeMusic;
	past.flags[sim::kKeepBikeFlag / 8] |= static_cast<std::uint8_t>(1 << sim::kKeepBikeFlag % 8);
	auto bike = from(past);
	if (!bike)
		return;
	PT_CHECK(bike->state().ride == sim::Ride::Bike && bike->scripts().music == script::kBikeMusic && kept(*bike));
	PT_CHECK(bike->checkBike() == sim::BikeCheck::CantGetOff);
	const formats::Save again = saved(*bike);
	PT_CHECK(again.ride == kOnBike && again.musicOverride == script::kBikeMusic);
	const int out = walk(*bike, 1, kRoad);
	for (int k = 0; k < 60; ++k)
		PT_CHECK(bike->step({}).has_value());
	PT_CHECK(bike->state().zone == kRoad && bike->state().ride == sim::Ride::Bike);

	formats::Save old = saved(*bike);
	PT_CHECK(old.zone == kRoad && old.ride == kOnBike);
	const std::uint16_t roadMusic = old.musicOverride;
	old.ride = 0;
	auto road = from(old);
	past.ride = 0;
	auto gate = from(past);
	past.x = 7;
	past.y = 3;  // the city's side of the guard, where a walker belongs
	past.flags[sim::kKeepBikeFlag / 8] = 0;
	auto walker = from(past);
	if (!road || !gate || !walker)
		return;
	PT_CHECK(road->state().ride == sim::Ride::Bike && gate->state().ride == sim::Ride::Bike);
	PT_CHECK(walker->step({}).has_value() && walker->state().ride == sim::Ride::Walk);
	// Off the gate's own tile first: it is taken by a step onto it, not from it (field-movement.md, Warps).
	for (int k = 0; k < 40; ++k)
		PT_CHECK(road->step({.dz = 1}).has_value());
	const int in = walk(*road, -1, kGate), city = walk(*road, -1, kCity);
	std::printf("play_test: a ride saved: the road after %d frames, music %#x; back in the gate after %d, the city %d, at (%d, %d)\n",
				out, roadMusic, in, city, road->state().x, road->state().z);
	PT_CHECK(road->state().zone == kCity && !kept(*road) && road->checkBike() == sim::BikeCheck::Allowed);

	formats::Save water = *blank;
	water.zone = kTwinleaf;
	water.x = 108;
	water.y = 893;
	water.facing = 1;
	water.ride = kOnWater;
	auto surf = from(water);
	if (!surf)
		return;
	PT_CHECK(surf->state().ride == sim::Ride::Surf && saved(*surf).ride == kOnWater);
	for (int k = 0; k < 40; ++k)
		PT_CHECK(surf->step({.dz = 1}).has_value());
	PT_CHECK(surf->state().ride == sim::Ride::Surf && surf->state().z > 893);
	water.ride = kUnknown;
	auto unknown = from(water);
	PT_CHECK(unknown && unknown->state().ride == sim::Ride::Walk);
}

}  // namespace pt::play_test
