// What play serves the scripts and shows for them: the requests served at once, the save's values, slots, walkways,
// the Great Marsh's steps, and props and lifts drawn.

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
#include "apps/play_types.h"
#include "apps/pocket_screen_menu.h"
#include "apps/swirl_screen.h"
#include "assets/zone_people.h"
#include "rom_fixture.h"
#include "script/tram.h"
#include "sim/eggs.h"

using namespace pt;
#include "play.h"

using namespace pt;

namespace pt::play_test {

namespace {

// 634's trip, a frame at a time as play runs it, the runner's count of `screenFrames` made here (script-commands/200-299.md,
// Commands 278 and 634): fade, flag 0x97C, the warp to zone 172, the wipe's sound, the key wait, then back to the tile
// it left, facing up, the flag cleared and the close. The trip's record is in the saved state.
void lighthouseViewed() {
	constexpr std::uint16_t kFlag = 0x97C, kWipeSound = 0x679, kKeyAt = 140;
	sim::FieldState field;
	field.zone = 164;
	field.x = 12;
	field.z = 34;
	script::ScriptState s;
	s.screen = script::Screen::Unnamed634;
	PT_CHECK(!apps::serveAtOnce(s) && s.screen);  // it stays for play's trip
	std::optional<script::WarpTo> out, back;
	std::vector<int> wipes;
	std::optional<int> flagOn, flagOff, taken, closed;
	for (int frame = 0; frame < 400 && s.screen; ++frame) {
		const bool key = frame == kKeyAt;
		const std::uint16_t before = s.screenFrames;
		PT_CHECK(apps::stepLighthouseView(field, s, key ? script::pad::b : 0).has_value());
		if (frame == 0) {
			PT_CHECK(s.lighthouseView == (script::LighthouseView{12, 34, false}) && s.fade && !s.fade->in);
			PT_CHECK(script::load(script::save(s))->lighthouseView == s.lighthouseView);
		}
		if (const auto to = std::exchange(s.warpTo, std::nullopt)) {
			(out ? back : out) = to;
		}
		if (!s.sounds.empty()) {
			PT_CHECK(s.sounds == std::vector<std::uint16_t>{kWipeSound});
			wipes.push_back(frame);
			s.sounds.clear();
		}
		const bool on = *script::flag(s, kFlag);
		if (on && !flagOn) {
			flagOn = frame;
		}
		if (!on && flagOn && !flagOff) {
			flagOff = frame;
		}
		if (s.lighthouseView && s.lighthouseView->keyTaken && !taken) {
			taken = frame;
			PT_CHECK(before >= 98 && s.screenFrames == 0);
		}
		if (!s.screen) {
			closed = frame;
		} else {
			++s.screenFrames;
		}
	}
	PT_CHECK((out == script::WarpTo{172, 847, 561, 1}) && (back == script::WarpTo{164, 12, 34, 0}));
	PT_CHECK(flagOn == 20 && taken == kKeyAt && flagOff == kKeyAt + 27 && closed == kKeyAt + 104);
	PT_CHECK((wipes == std::vector<int>{83, kKeyAt + 3}) && !s.lighthouseView && s.fade && s.fade->in);
}

}  // namespace

// 473's list of leaders, 171's screen in a mode it has not and 726's extra save are served in the frame they
// are asked (O142, O133); 437's, 712's, 782's and 169's screens and 800's swirl stay.
void servedAtOnce() {
	script::ScriptState scripts;
	scripts.extraSaveAsked = true;
	scripts.recordsScreen = std::uint8_t{1};
	scripts.frontierRecord = script::FrontierRecord{};
	scripts.towerRecord = script::TowerRecord{1, 2};
	constexpr std::uint16_t kNoBoxMode = 99;
	scripts.screen = script::Screen::Boxes;  // in a mode that 171 has not
	scripts.screenWords[0] = kNoBoxMode;
	PT_CHECK(apps::serveAtOnce(scripts));
	PT_CHECK(!scripts.extraSaveAsked && scripts.recordsScreen == 1);
	PT_CHECK(scripts.frontierRecord && !scripts.towerRecord && !scripts.screen);
	scripts.towerRecord = script::TowerRecord{0, 1};  // the streaks' page stays for TowerRecordPlay
	(void)apps::serveAtOnce(scripts);
	PT_CHECK(scripts.towerRecord.has_value());
	scripts.towerRecord.reset();
	PT_CHECK(!apps::serveAtOnce(scripts));
	scripts.screen = script::Screen::Phrase;  // 782's screen is served by the field menus
	(void)apps::serveAtOnce(scripts);
	PT_CHECK(scripts.screen == script::Screen::Phrase);
	// 176's game clear stays; as it opens, play heals the party and asks for the save (script-commands/100-199.md,
	// Command 176), once.
	scripts.screen = script::Screen::GameClear;
	(void)apps::serveAtOnce(scripts);
	PT_CHECK(scripts.screen == script::Screen::GameClear && scripts.heal && scripts.saveAsked);
	scripts.heal = scripts.saveAsked = false;
	scripts.screenFrames = 1;
	(void)apps::serveAtOnce(scripts);
	PT_CHECK(scripts.screen == script::Screen::GameClear && !scripts.heal && !scripts.saveAsked);
	scripts.screenFrames = 0;
	scripts.screen.reset();
	// A script that opens 169's screen waits until play closes it: one entry (its offset 2, past the 0xFD13 that ends
	// the table), then 169 and 2 (end).
	constexpr std::uint16_t kBallCapsules = 169, kEnd = 2, kTableEnd = 0xFD13;
	const std::vector<std::uint8_t> file{2, 0, 0, 0, kTableEnd & 0xFF, kTableEnd >> 8, kBallCapsules & 0xFF, kBallCapsules >> 8,
										 kEnd, 0};
	const script::Files files = [&file](std::uint16_t n) -> rom::Result<rom::Bytes> {
		return n == 0 ? rom::Result<rom::Bytes>(rom::Bytes(file)) : std::unexpected(rom::Error{"no such file"});
	};
	const script::Commands commands = script::Commands::engine();
	script::ScriptState opened;
	PT_CHECK(script::start(opened, files, {0, 0, 0}).has_value());
	for (int frame = 0; frame < 3 && !opened.contexts.empty(); ++frame) {
		PT_CHECK(script::step(opened, commands, files).has_value());
		(void)apps::serveAtOnce(opened);
	}
	PT_CHECK(!opened.contexts.empty() && opened.screen == script::Screen::BallCapsules);
	opened.screen.reset();
	for (int frame = 0; frame < 3 && !opened.contexts.empty(); ++frame) {
		PT_CHECK(script::step(opened, commands, files).has_value());
	}
	PT_CHECK(opened.contexts.empty());
	lighthouseViewed();
}

// The Battle Tower's rest, as zones 330 and 331 run it after the player chooses to rest (script-commands/400-499.md,
// Command 477): the challenge kept (477 39), the block freed (476), the save (301), then 477 2. Play writes the save,
// then the reset's screen stays, the script never goes on, and the window goes to the title.
void towerRest() {
	constexpr std::uint16_t kMake = 475, kTower = 477, kKeep = 39, kFree = 476, kSave = 301, kReset = 2, kSet = 40,
							kEnd = 2, kTableEnd = 0xFD13, kAnswer = 0x800C, kAfter = 0x8000;
	std::vector<std::uint8_t> file{2, 0, 0, 0, kTableEnd & 0xFF, kTableEnd >> 8};
	for (const std::uint16_t h : {kMake, std::uint16_t{0}, std::uint16_t{0}, kTower, kKeep, std::uint16_t{0},
								  std::uint16_t{0}, kFree, kSave, kAnswer, kTower, kReset, std::uint16_t{0},
								  std::uint16_t{0}, kSet, kAfter, std::uint16_t{1}, kEnd}) {
		file.push_back(static_cast<std::uint8_t>(h & 0xFF));
		file.push_back(static_cast<std::uint8_t>(h >> 8));
	}
	const script::Files files = [&file](std::uint16_t n) -> rom::Result<rom::Bytes> {
		return n == 0 ? rom::Result<rom::Bytes>(rom::Bytes(file)) : std::unexpected(rom::Error{"no such file"});
	};
	const script::Commands commands = script::Commands::engine();
	script::Input input;
	apps::giveFrontier(input, nullptr);  // a new game's records, as play gives them
	script::ScriptState s;
	PT_CHECK(script::start(s, files, {0, 0, 0}).has_value());
	bool saved = false;
	constexpr int kFrames = 60;
	for (int frame = 0; frame < kFrames; ++frame) {
		auto stepped = script::step(s, commands, files, input);
		PT_CHECK(stepped.has_value());
		if (!stepped) {
			std::fprintf(stderr, "towerRest frame %d: %s\n", frame, stepped.error().message.c_str());
			return;
		}
		(void)apps::serveAtOnce(s);
		if (s.saveAsked) {  // as Game writes it (Game::saveFinished)
			PT_CHECK(!apps::resetToTitle(s));
			s.saveAsked = false;
			s.saveWritten = saved = true;
		}
	}
	PT_CHECK(saved && apps::resetToTitle(s) && !s.contexts.empty() && script::variable(s, kAfter) == 0);
}

// 480 and 484 in play read section 23 of the save play started from, a new game's zeros without one
// (apps::giveFrontier; script-commands/400-499.md, Commands 480 and 484).
void frontierGiven() {
	constexpr std::uint16_t kRank = 480, kByte = 484, kEnd = 2, kTableEnd = 0xFD13, kRanked = 0x8004, kRead = 0x8005;
	const std::vector<std::uint8_t> file{2, 0, 0, 0, kTableEnd & 0xFF, kTableEnd >> 8, kRank & 0xFF, kRank >> 8,
										 kRanked & 0xFF, kRanked >> 8, kByte & 0xFF, kByte >> 8,
										 kRead & 0xFF, kRead >> 8, kEnd, 0};
	const script::Files files = [&file](std::uint16_t n) -> rom::Result<rom::Bytes> {
		return n == 0 ? rom::Result<rom::Bytes>(rom::Bytes(file)) : std::unexpected(rom::Error{"no such file"});
	};
	const script::Commands commands = script::Commands::engine();
	const auto answers = [&](const formats::Save *save) -> std::pair<std::uint16_t, std::uint16_t> {
		script::Input input;
		apps::giveFrontier(input, save);
		script::ScriptState s;
		PT_CHECK(script::start(s, files, {0, 0, 0}).has_value() && script::step(s, commands, files, input).has_value());
		PT_CHECK(s.contexts.empty());
		return {script::variable(s, kRanked).value_or(0xFFFF), script::variable(s, kRead).value_or(0xFFFF)};
	};
	formats::Save save;
	save.frontier[0] = 150;  // the Tower's best streak: the third tier
	save.frontierMarks = 1 << 13 | 1 << 0;  // the first two tiers ended
	save.frontierByte = 7;
	PT_CHECK((answers(&save) == std::pair<std::uint16_t, std::uint16_t>{3, 7}));
	PT_CHECK((answers(nullptr) == std::pair<std::uint16_t, std::uint16_t>{0, 0}));
}

// 302 and 303 answer from the save's section 14, and nothing is in use without a save (apps::giveUsedRecords;
// script-commands/300-399.md, Commands 302 and 303).
void usedRecordsGiven() {
	constexpr std::uint16_t kRecord = 302, kPhoto = 303, kEnd = 2, kTableEnd = 0xFD13, kRecords = 0x8004,
							kPhotos = 0x8005, kX = 3;
	const std::vector<std::uint8_t> file{2, 0, 0, 0, kTableEnd & 0xFF, kTableEnd >> 8, kRecord & 0xFF, kRecord >> 8,
										 kX, 0, kRecords & 0xFF, kRecords >> 8, kPhoto & 0xFF, kPhoto >> 8,
										 kX, 0, kPhotos & 0xFF, kPhotos >> 8, kEnd, 0};
	const script::Files files = [&file](std::uint16_t n) -> rom::Result<rom::Bytes> {
		return n == 0 ? rom::Result<rom::Bytes>(rom::Bytes(file)) : std::unexpected(rom::Error{"no such file"});
	};
	const script::Commands commands = script::Commands::engine();
	const auto answers = [&](const formats::Save *save) -> std::pair<std::uint16_t, std::uint16_t> {
		script::Input input;
		apps::giveUsedRecords(input, save);
		script::ScriptState s;
		PT_CHECK(script::start(s, files, {0, 0, 0}).has_value());
		for (int frame = 0; frame < 4 && !s.contexts.empty(); ++frame) {
			PT_CHECK(script::step(s, commands, files, input).has_value());
		}
		PT_CHECK(s.contexts.empty());
		return {script::variable(s, kRecords).value_or(0xFFFF), script::variable(s, kPhotos).value_or(0xFFFF)};
	};
	formats::Save save;
	save.usedRecords = 1 << kX;
	PT_CHECK((answers(&save) == std::pair<std::uint16_t, std::uint16_t>{1, 0}));
	save.usedPhotos = 1 << kX;
	PT_CHECK((answers(&save) == std::pair<std::uint16_t, std::uint16_t>{1, 1}));
	PT_CHECK((answers(nullptr) == std::pair<std::uint16_t, std::uint16_t>{0, 0}));
}

// 655 gets the save's Hall of Fame count, its low 16 bits; none where its ring is broken; a new game's 0 without a
// save (apps::giveFameEntries; script-commands/600-699.md, Command 655).
void fameEntriesGiven() {
	constexpr std::uint32_t kCount = 0x10007, kLow = 7;
	const auto given = [](const formats::Save *save) {
		script::Input input;
		apps::giveFameEntries(input, save);
		return input.fameEntries;
	};
	formats::Save save;
	save.fameEntries = kCount;
	PT_CHECK(given(&save) == std::optional<std::uint16_t>(kLow));
	save.fameEntries = std::nullopt;
	PT_CHECK(!given(&save));
	PT_CHECK(given(nullptr) == std::optional<std::uint16_t>(0));
}

// 591 and 593 get the save's box slots, a new game's empty ones without a save, and a Pokémon caught into a box laid
// over its slot (apps::giveBoxMembers; script-commands/500-599.md, Commands 590, 591 and 593).
void boxMembersGiven() {
	constexpr std::uint16_t kSaved = 65, kCaught = 66, kId = 12345;
	formats::Save save;
	formats::PartyMember m;
	m.section(0)[4] = kId & 0xFF;
	m.section(0)[5] = kId >> 8;
	save.boxes[kSaved] = m;
	sim::battle::Battler caught;
	caught.trainerId = 0x10000u + kId;
	caught.egg = true;
	sim::boxes::Boxes boxes;
	boxes.slots[kSaved] = sim::boxes::Saved{kSaved};
	boxes.slots[kCaught] = caught;
	script::Input input;
	apps::giveBoxMembers(input, &save, boxes);
	const auto &b = *input.boxMembers;
	PT_CHECK(b.size() == script::kBoxSlots && std::ranges::count_if(b, [](const auto &o) { return !o; }) == script::kBoxSlots - 2);
	PT_CHECK(b[kSaved] && b[kSaved]->trainerId == kId && !b[kSaved]->egg);
	PT_CHECK(b[kCaught] && b[kCaught]->trainerId == kId && b[kCaught]->egg);
	apps::giveBoxMembers(input, nullptr, {});
	PT_CHECK(std::ranges::none_of(*input.boxMembers, [](const auto &o) { return o.has_value(); }));
}

// 800's swirl stays open through play's serving and is drawn from its first picture, until the runner ends it and the
// script goes on, 266 frames after 800 (field-menus.md, The swirl).
void swirlServed() {
	constexpr std::uint16_t kSwirl = 800, kEnd = 2, kTableEnd = 0xFD13;
	const std::vector<std::uint8_t> file{2, 0, 0, 0, kTableEnd & 0xFF, kTableEnd >> 8, kSwirl & 0xFF, kSwirl >> 8, kEnd, 0};
	const script::Files files = [&file](std::uint16_t n) -> rom::Result<rom::Bytes> {
		return n == 0 ? rom::Result<rom::Bytes>(rom::Bytes(file)) : std::unexpected(rom::Error{"no such file"});
	};
	const script::Commands commands = script::Commands::engine();
	script::ScriptState s;
	PT_CHECK(script::start(s, files, {0, 0, 0}).has_value());
	std::uint32_t frames = 0, shown = 0;
	PT_CHECK(script::step(s, commands, files).has_value());
	(void)apps::serveAtOnce(s);
	while (s.screen == script::Screen::Overlay121 && frames < 2 * apps::kSwirlFrames) {
		++frames;
		PT_CHECK(script::step(s, commands, files).has_value());
		(void)apps::serveAtOnce(s);
		if (s.screen == script::Screen::Overlay121) {
			shown += apps::swirlAt(s.screenFrames).shown;
			PT_CHECK(s.screenFrames == frames);
		}
	}
	PT_CHECK(frames == apps::kSwirlFrames && !s.screen);
	PT_CHECK(shown == apps::kSwirlFrames - 11);  // from the first picture, 11 frames after 800
	if (!s.contexts.empty()) {
		PT_CHECK(script::step(s, commands, files).has_value());
	}
	PT_CHECK(s.contexts.empty());
}

// 442's friendship (tools/harness/script_party_misc.py): the amount, × 150 / 100 with a Soothe Bell, + 1 in a Luxury
// Ball and + 1 hatched at the place, up to 255; the ball and egg place from the catch, else the saved entry, where
// D's "far away" 3002 gives B's own place.
void friendshipGains() {
	sim::battle::Battler b{};
	b.friendship = 100;
	b.personality = 7;
	std::vector<std::array<std::uint8_t, 2>> holds(300);
	holds[218] = {0x35, 0};
	PT_CHECK(apps::friendshipAfter(b, 3, {4, 0}, 1, holds) == 103);
	PT_CHECK(apps::friendshipAfter(b, 3, {4, 1}, 1, holds) == 104 && apps::friendshipAfter(b, 3, {4, 2}, 1, holds) == 103);
	PT_CHECK(apps::friendshipAfter(b, 5, {11, 1}, 1, holds) == 107);
	b.item = 218;
	PT_CHECK(apps::friendshipAfter(b, 3, {4, 0}, 1, holds) == 104 && apps::friendshipAfter(b, 5, {11, 1}, 1, holds) == 109);
	b.friendship = 250;
	PT_CHECK(apps::friendshipAfter(b, 200, {}, 1, holds) == 255);
	std::vector<sim::wild::Catch> caught(1);
	caught[0].personality = 7, caught[0].ball = 11, caught[0].eggPlace = 5;
	std::vector<formats::PartyMember> saved(2);
	saved[0].personality = 7, saved[1].personality = 8;
	saved[1].section(3)[0x16] = 0xBA, saved[1].section(3)[0x17] = 0x0B, saved[1].section(3)[0x1B] = 4;
	saved[1].section(1)[0x1C] = 9;
	const auto fromCatch = apps::memberOrigin(b, caught, saved);
	PT_CHECK(fromCatch.ball == 11 && fromCatch.eggPlace == 5);
	b.personality = 8;
	const auto fromSave = apps::memberOrigin(b, caught, saved);
	PT_CHECK(fromSave.ball == 4 && fromSave.eggPlace == 9);
	b.personality = 9;
	PT_CHECK(apps::memberOrigin(b, caught, saved).ball == 0);
	// A member read from the save keeps its ball and egg place for the battle's friendship (battle.md, Friendship).
	const auto read = apps::savedBattler(saved[1]);
	PT_CHECK(read && read->ball == 4 && read->eggPlace == 9);
}

// 811's event bits and 695's marks come from the saved entry with the member's personality; a member not in the save
// has none (O132, O134).
void eventSlots() {
	std::vector<sim::battle::Battler> party(3);
	party[0].personality = 11, party[1].personality = 22, party[2].personality = 33;
	std::vector<formats::PartyMember> saved(3);
	saved[0].personality = 22, saved[1].personality = 11, saved[2].personality = 44;
	saved[0].section(1)[0x18] = 0x09;  // event bit and form 1
	saved[1].section(1)[0x18] = 0x02;  // a gender bit only
	saved[2].section(1)[0x18] = 0x01;
	PT_CHECK(apps::partyEventSlots(party, saved) == 0x02);
	PT_CHECK(apps::partyEventSlots(party, {}) == 0);
	// 695's mark: bit 2 of the word at + 4 (O134).
	saved[1].flags = 0x04;
	saved[0].flags = 0x03;
	PT_CHECK(apps::partyBadSlots(party, saved) == 0x01 && apps::partyBadSlots(party, {}) == 0);
	// 559's count: ribbons any member holds, once each, bits past each run not counted, an egg's not counted
	// (tools/harness/script_ribbons.py).
	saved[1].section(0)[0x1C] = 0x07;  // member 0: three ribbons
	saved[0].section(0)[0x1C] = 0x03;  // member 1: two of the same
	saved[0].section(1)[0x14] = 0x01;  // and one more
	saved[0].section(0)[0x1F] = 0xF0;  // past A's 28 ribbon bits
	saved[0].section(2)[0x1A] = 0xF0;  // past C's 20
	PT_CHECK(apps::partyRibbonCount(party, saved) == 4 && apps::partyRibbonCount(party, {}) == 0);
	party[0].egg = true;
	PT_CHECK(apps::partyRibbonCount(party, saved) == 3);
}

// 757's numbers as the harness saw them: 1234 in 6 with spaces and with zeros, 120,000 in 6, and 1234 unpadded (O136).
void paddedNumbers() {
	using script::NumberPad;
	constexpr std::uint16_t zero = 0x121, space = 0x1E2;
	const auto digits = [&](std::initializer_list<int> ds) {
		std::vector<std::uint16_t> out;
		for (const int d : ds)
			out.push_back(d < 0 ? space : static_cast<std::uint16_t>(zero + d));
		return out;
	};
	PT_CHECK(apps::paddedDigits({1234, 6, NumberPad::Spaces}) == digits({-1, -1, 1, 2, 3, 4}));
	PT_CHECK(apps::paddedDigits({1234, 6, NumberPad::Zeros}) == digits({0, 0, 1, 2, 3, 4}));
	PT_CHECK(apps::paddedDigits({120000, 6, NumberPad::Spaces}) == digits({1, 2, 0, 0, 0, 0}));
	PT_CHECK(apps::paddedDigits({1234, 6, NumberPad::None}) == digits({1, 2, 3, 4}));
	PT_CHECK(apps::paddedDigits({0, 3, NumberPad::None}) == digits({0}));
}

// The battle's outcomes as the game's words: a catch 4 and a run 5 (tools/harness/view_battle_caught.py).
void battleWords() {
	PT_CHECK(apps::battleResult(sim::wild::Outcome::Won) == 1 && apps::battleResult(sim::wild::Outcome::Lost) == 2);
	PT_CHECK(apps::battleResult(sim::wild::Outcome::Caught) == 4 && apps::battleResult(sim::wild::Outcome::Ran) == 5);
}

// A walkway prop's place: room 0's middle prop (460 at (8, 0, 8), flags 6: two quarter turns, taken back) and room
// 1's raised one (463 at (15, 3, 8), flags 0xD: turned about x), at rotation 1 (field-movement.md, Walkways); then the
// rotation shown during a turn.
void walkwayPlaced() {
	constexpr float kQuarter = std::numbers::pi_v<float> / 2;
	const apps::WalkwayPlace middle = apps::walkwayPlace({460, 8, 0, 8, 6}, 1);
	PT_CHECK(middle.at == (std::array<float, 3>{136, 0, 136}) && !middle.aboutX);
	PT_CHECK(std::abs(middle.angle - kQuarter) < 1e-6f);
	const apps::WalkwayPlace raised = apps::walkwayPlace({463, 15, 3, 8, 0xD}, 1);
	PT_CHECK(raised.at == (std::array<float, 3>{248, 56, 136}) && raised.aboutX && std::abs(raised.angle) < 1e-6f);
	// During 374's turn the rotation shown is short of the new one by the 1/64 turns to come, one every 2 frames.
	const auto near = [](float a, float b) { return std::abs(a - b) < 1e-6f; };
	PT_CHECK(near(apps::walkwayQuarters({0, 1, {}}), 1));
	PT_CHECK(near(apps::walkwayQuarters({0, 1, script::WalkwayTurn{0, 0}}), 0));
	// The game's steps (field_walkway_turn.py): the first 3 frames after the 374, then every 2, the last at 33 (65).
	PT_CHECK(near(apps::walkwayQuarters({0, 1, script::WalkwayTurn{0, 2}}), 0));
	PT_CHECK(near(apps::walkwayQuarters({0, 1, script::WalkwayTurn{0, 3}}), 1.0f / 16));
	PT_CHECK(near(apps::walkwayQuarters({0, 1, script::WalkwayTurn{0, 17}}), 0.5f));
	PT_CHECK(near(apps::walkwayQuarters({0, 1, script::WalkwayTurn{0, 32}}), 15.0f / 16));
	PT_CHECK(near(apps::walkwayQuarters({0, 1, script::WalkwayTurn{0, 33}}), 1));
	PT_CHECK(near(apps::walkwayQuarters({0, 3, script::WalkwayTurn{1, 9}}), 3.75f));
	PT_CHECK(near(apps::walkwayQuarters({0, 2, script::WalkwayTurn{2, 33}}), 1));
	PT_CHECK(near(apps::walkwayQuarters({0, 2, script::WalkwayTurn{2, 64}}), 31.0f / 16));
	PT_CHECK(near(apps::walkwayQuarters({0, 2, script::WalkwayTurn{2, 65}}), 2));
}

// A Great Marsh step, as tools/harness/field_marsh_steps.py saw it: nothing without flag 0x967; with it a step, the
// visit's end at 500, and with no balls the end and no step.
void marshStepped() {
	script::ScriptState scripts;
	scripts.marsh.steps = 5;
	scripts.marsh.balls = script::kMarshBalls;
	const auto none = apps::marshStep(scripts);
	PT_CHECK(none && !*none && scripts.marsh.steps == 5);
	PT_CHECK(script::setFlag(scripts, script::kMarshFlag, true));
	const auto counted = apps::marshStep(scripts);
	PT_CHECK(counted && !*counted && scripts.marsh.steps == 6);
	scripts.marsh.steps = apps::kMarshStepLimit - 1;
	const auto timeUp = apps::marshStep(scripts);
	PT_CHECK(timeUp && *timeUp == apps::kMarshTimeUpScript && scripts.marsh.steps == apps::kMarshStepLimit);
	scripts.marsh.steps = 5;
	scripts.marsh.balls = 0;
	const auto noBalls = apps::marshStep(scripts);
	PT_CHECK(noBalls && *noBalls == apps::kMarshNoBallsScript && scripts.marsh.steps == 5);
}

// 594's count is the box slots that hold a Pokémon: none, then slots 0, 31 and 539, as the harness checked
// (script-commands/500-599.md, Command 594).
void boxSlotsCounted() {
	sim::wild::State wild;
	PT_CHECK(apps::filledBoxSlots(wild) == 0);
	for (const std::size_t slot : {0u, 31u, 539u}) {
		wild.boxes.slots[slot] = sim::boxes::Saved{static_cast<std::uint16_t>(slot)};
	}
	PT_CHECK(apps::filledBoxSlots(wild) == 3);
}

// 641's conditions: a traded member's are its record's (tools/harness/trade_condition.py), any other member's 0.
void conditionsGiven() {
	sim::wild::State wild;
	constexpr std::uint32_t kTradedPersonality = 0x12345678;
	constexpr std::uint8_t kCondition = 20;
	wild.party.resize(2);
	wild.party[1].personality = kTradedPersonality;
	sim::trade::Traded traded;
	traded.personality = kTradedPersonality;
	traded.contest.fill(kCondition);
	wild.traded.push_back(traded);
	const auto conditions = apps::partyConditions(wild);
	PT_CHECK((conditions.size() == 2 && conditions[0] == std::array<std::uint8_t, script::kConditions>{} &&
			 conditions[1] == traded.contest));
}

// 572's prop in Hearthome City's zone 105 (script-commands/500-599.md, Command 572): still until kPropFirstFrame, then
// a new pose every kPropPoseFrames frames, and after as many rounds of its poses as the set (4, and the Battle Tower's
// 3) back on the first and still.
void propAnimated(const rom::Image &image, const fs::Tree &tree, apps::PlayOptions options) {
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	PT_CHECK(device.has_value());
	if (!device) {
		return;
	}
	auto renderer = render::Renderer::create(**device, render::Settings::accurate());
	PT_CHECK(renderer.has_value());
	if (!renderer) {
		return;
	}
	options.zone = 105;
	auto game = apps::Game::create(image, options);
	auto drawing = apps::PlayDrawing::create(*renderer, image, tree, nullptr, options);
	PT_CHECK(game && drawing);
	if (!game || !drawing) {
		return;
	}
	std::uint8_t set = 4;
	const auto uvs = [&](std::optional<std::uint16_t> elapsed) {
		(*drawing)->showPropAnimation(elapsed ? std::optional(script::PropAnimation{0, set, *elapsed}) : std::nullopt);
		auto scene = (*drawing)->at((*game)->state(), 4.0f / 3);
		std::vector<std::array<float, 2>> out;
		if (scene) {
			for (const render::Vertex &v : scene->vertices) {
				out.push_back(v.uv);
			}
		}
		return out;
	};
	constexpr std::uint16_t kFirst = apps::kPropFirstFrame, kStep = apps::kPropPoseFrames;
	const auto still = uvs(std::nullopt), before = uvs(kFirst - 1), first = uvs(kFirst), second = uvs(kFirst + kStep);
	PT_CHECK(!still.empty() && before == still && first.size() > still.size() && second.size() == first.size() &&
			 second != first && uvs(kFirst + 1) == first);
	// The poses come round again: the last step shows the first pose, and so does every frame after it.
	std::uint16_t poses = 1;
	while (poses < 100 && uvs(static_cast<std::uint16_t>(kFirst + poses * kStep)) != first) {
		++poses;
	}
	for (set = 4; set >= 3; --set) {
		const auto last = static_cast<std::uint16_t>(kFirst + poses * kStep * set);
		PT_CHECK(poses > 1 && poses < 100 && uvs(last) == first && uvs(last + kStep) == first &&
				 uvs(last - kStep) != first);
	}
}

// 604's lift is drawn at its height (field-movement.md, Lifts): in zone 291, at the top, its model's copy stands 128
// units above where the map places it, below none; standing still, as the map has it.
void liftDrawn(const rom::Image &image, const fs::Tree &tree, apps::PlayOptions options) {
	auto device = render::Device::create({.api = render::Api::Vulkan, .software = true});
	PT_CHECK(device.has_value());
	if (!device) {
		return;
	}
	auto renderer = render::Renderer::create(**device, render::Settings::accurate());
	PT_CHECK(renderer.has_value());
	if (!renderer) {
		return;
	}
	options.zone = 291;
	options.at = std::array<std::int32_t, 2>{11, 23};
	auto game = apps::Game::create(image, options);
	auto drawing = apps::PlayDrawing::create(*renderer, image, tree, nullptr, options);
	PT_CHECK(game && drawing);
	if (!game || !drawing) {
		return;
	}
	const auto heights = [&](std::optional<sim::LiftRide> lift) {
		(*drawing)->showLift(lift);
		auto scene = (*drawing)->at((*game)->state(), 4.0f / 3);
		std::vector<float> out;
		if (scene) {
			for (const render::Batch &b : scene->main.batches) {
				for (std::uint32_t k = b.first; k < b.first + b.count; ++k) {
					out.push_back(scene->vertices[scene->indices[k]].position[1]);
				}
			}
		}
		return out;
	};
	constexpr float kRise = 128;  // 144.0 from 16.0
	const auto still = heights(std::nullopt), below = heights(sim::LiftRide{0, 0, sim::kLiftStill}),
			   above = heights(sim::LiftRide{0, 1, sim::kLiftStill});
	PT_CHECK(!still.empty() && below == still && above.size() == still.size());
	// The copy is drawn after the scenery: what is in one scene and not the other, in order, differs by the rise.
	std::multiset<float> gone(still.begin(), still.end()), added;
	for (const float y : above) {
		if (const auto at = gone.find(y); at != gone.end()) {
			gone.erase(at);
		} else {
			added.insert(y);
		}
	}
	std::vector<float> rises;
	for (auto a = added.begin(), g = gone.begin(); a != added.end() && g != gone.end(); ++a, ++g) {
		rises.push_back(*a - *g);
	}
	std::printf("play_test: lift drawn: %zu of %zu vertices moved\n", rises.size(), still.size());
	PT_CHECK(!rises.empty() && rises.size() == added.size() && added.size() == gone.size() &&
			 std::ranges::all_of(rises, [](float r) { return r == kRise; }));
}

// A ride on the Great Marsh's tram from the game's own scripts, end to end (script-commands/500-599.md, Command 527):
// at the south stop's sign of the tram (zone 509, (69, 106)) A takes the menu's first stop, the north one; the ride is
// one, with the player aboard, and leaves them at that stop, in its zone, with no script left.
static void tramWhole(const rom::Image &image, apps::PlayOptions options) {
	constexpr int kPressEvery = 12, kFrames = 1200, kRideFrames = 580;
	constexpr std::uint16_t kSouth = 509, kNorth = 504;
	constexpr std::uint8_t kNorthStop = 0;
	options.zone = kSouth;
	options.at = std::array<std::int32_t, 2>{69, 107};
	options.facing = sim::Facing::Up;
	auto made = apps::Game::create(image, options);
	PT_CHECK(made.has_value());
	if (!made) {
		return;
	}
	apps::Game &g = **made;
	int aboard = 0, over = 0;
	std::size_t rows = 0;
	for (int k = 0; k < kFrames && over == 0; ++k) {
		auto stepped = g.step({}, k % kPressEvery == 0);
		PT_CHECK(stepped.has_value());
		if (!stepped) {
			return;
		}
		if (const auto &menu = g.scripts().menu) {
			rows = std::max(rows, menu->options.size());
		}
		if (const auto &ride = g.scripts().tramRide) {
			PT_CHECK(ride->from == 2 && ride->to == kNorthStop && ride->aboard);
			PT_CHECK(g.gymModels().size() == 1);  // the tram, over each zone's edge
			++aboard;
		}
		over = aboard > 0 && !g.scripts().tramRide && g.scripts().contexts.empty() ? k : 0;
	}
	const sim::FieldState &s = g.state();
	PT_CHECK(rows == 5 && aboard == kRideFrames && over > 0 && g.scriptError().empty());
	PT_CHECK(g.scripts().tramStop == kNorthStop && s.zone == kNorth && s.x == 62 && s.z == 39);
}

// The Great Marsh's tram with the player aboard, stop 2 to 1 (script-commands/500-599.md, Command 527): the player's
// first move, the tram 8 units south of them on the way, and both at the stop as the script goes on.
void tramRidden(const rom::Image &image, apps::PlayOptions options) {
	tramWhole(image, options);
	constexpr std::int32_t kX = 65, kFromZ = 107, kToZ = 81;
	constexpr int kFirstMove = 63, kGoesOn = 412;
	options.zone = script::kFirstTramZone;
	options.at = std::array<std::int32_t, 2>{kX, kFromZ};
	options.scripts.tramStop = std::uint8_t{1};
	options.scripts.tramRide = script::TramRide{2, 1, true};
	auto game = apps::Game::create(image, options);
	PT_CHECK(game.has_value());
	if (!game) {
		return;
	}
	const std::int32_t start = sim::position((*game)->state())[2];
	int moved = 0, over = 0;
	for (int frame = 1; frame <= 2 * kGoesOn && over == 0; ++frame) {
		PT_CHECK((*game)->step({}).has_value());
		const std::int32_t z = sim::position((*game)->state())[2];
		moved = moved == 0 && z != start ? frame : moved;
		over = (*game)->scripts().tramRide ? 0 : frame;
		const auto shown = (*game)->gymModels();
		PT_CHECK(shown.size() == 1 && shown[0].model == script::kTramModel && shown[0].at[2] == z + script::kTramBehind);
	}
	const sim::FieldState &s = (*game)->state();
	PT_CHECK(moved == kFirstMove && over == kGoesOn && s.x == kX && s.z == kToZ);
	// The ride went over a border between two of the marsh's zones, which keeps the tram's stop.
	PT_CHECK(s.zone != script::kFirstTramZone && (*game)->scripts().tramStop == std::uint8_t{1});
	if (moved != kFirstMove || over != kGoesOn) {
		std::fprintf(stderr, "tramRidden: moved at %d, over at %d, at %d,%d\n", moved, over, s.x, s.z);
	}
}

// 682's phrase: entry 0 split at entry 1's characters after each slot, each piece's word ids by their text; a phrase
// that does not split so gives none (apps::fixedPhraseWords; script-commands/600-699.md, Command 682).
void fixedPhraseFound() {
	using formats::Token;
	const auto text = [](std::vector<std::uint16_t> codes) {
		formats::Message m;
		for (const std::uint16_t c : codes) {
			m.tokens.push_back(Token{Token::Kind::Character, c, {}});
		}
		return m;
	};
	constexpr std::uint16_t kSlot = 0x11C, kSpace = 0x1DE, kBreak = 0xE000;
	formats::Message slots;
	for (std::uint16_t s = 0; s < 4; ++s) {
		slots.tokens.push_back(Token{Token::Kind::Command, kSlot, {s, 0}});
		if (s < 3) {
			slots.tokens.push_back(Token{s == 1 ? Token::Kind::Layout : Token::Kind::Character, s == 1 ? kBreak : kSpace, {}});
		}
	}
	// Words 0-4: "A", "BC", "A" again, "D", "EF".
	const std::vector<formats::Message> words{text({1}), text({2, 3}), text({1}), text({4}), text({5, 6})};
	const auto wordText = [&](std::uint16_t id) { return id < words.size() ? &words[id] : nullptr; };
	formats::Message phrase = text({2, 3, kSpace, 1});
	phrase.tokens.push_back(Token{Token::Kind::Layout, kBreak, {}});
	for (const std::uint16_t c : {std::uint16_t{4}, kSpace, std::uint16_t{5}, std::uint16_t{6}}) {
		phrase.tokens.push_back(Token{Token::Kind::Character, c, {}});
	}
	const auto found = apps::fixedPhraseWords(phrase, slots, wordText);
	PT_CHECK(found && (*found)[0] == std::vector<std::uint16_t>{1} && ((*found)[1] == std::vector<std::uint16_t>{0, 2}) &&
			 (*found)[2] == std::vector<std::uint16_t>{3} && (*found)[3] == std::vector<std::uint16_t>{4});
	PT_CHECK(!apps::fixedPhraseWords(text({2, 3}), slots, wordText));  // no space or break to split at
	PT_CHECK(!apps::fixedPhraseWords(phrase, text({1}), wordText));     // no slots
}

}  // namespace pt::play_test
