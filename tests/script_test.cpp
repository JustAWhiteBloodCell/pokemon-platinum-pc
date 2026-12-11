// The script runner on scripts built here; and, when PT_ROM names the player's ROM, every entry of every script file
// run until it ends or stops, with the commands that stop the most listed (docs/design/script-runner.md, Coverage).

#include <algorithm>
#include <cstdlib>
#include <map>
#include <tuple>

#include "formats/sound.h"
#include "fs/tree.h"
#include "rom_fixture.h"
#include "formats/item.h"
#include "formats/trade.h"
#include "script/movement.h"
#include "script/runner.h"
#include "script/looks.h"
#include "script/score.h"
#include "script/shop.h"

using namespace pt;
using test::Blob;

namespace {

namespace cmd = formats::command;

// Command ids of the meanings the engine knows, written again so a changed id in script::Command shows here.
constexpr std::uint16_t playSound = 73, compareNumber = 17, compareVariables = 18, setFlag = 30, clearFlag = 31, testFlag = 32,
						setFlagAt = 35, testFlagAt = 37, add = 38, subtract = 39, setNumber = 40, copy = 41,
						setValue = 42, showMessage = 44, waitPress = 49, waitKey = 48, closeMessage = 52, dropWindow = 53, playerTile = 105, startFade = 188, waitFade = 189, countDown = 3,
						changePlayer = 203, applyPlayer = 204, giveItem = 123, takeItem = 124, bagRoom = 125, bagHas = 126, removePerson = 101, setMovement = 109, openStarters = 180, takeStarter = 181, restartField = 161, blankScreens = 337, bufferOtherName = 207, readStarter = 222, rivalBattle = 293, givePokemon = 150, bufferRivalStarter = 220, pauseMovement = 98, resumeMovement = 99, playMusic = 80, partyMemberSpecies = 408, bufferNumber = 213, makeStandIn = 776, dropStandIn = 777, setUpList = 68, partyCount = 375, memberWithMove = 154, bufferMemberName = 214, cutIn = 197, startBreak = 670, surf = 192, waterfall = 193, rockClimb = 191, flash = 195, defog = 196, strengthFlag = 463, flashFlag = 464, defogFlag = 465, readCompanion = 352, setCompanion = 353, readFame = 358, setFame = 359, giveWatch = 305, hasWatch = 306, addWatchApp = 307, hasWatchApp = 308, addListOption = 70, showList = 71, regionalSeenCount = 286, markSection12 = 674, giveJournal = 460, addJournal = 461, addRecord = 566, recordRoom = 568, playerFacing = 445, showPeople = 813, unshowPeople = 814, unshowLifted = 825, liftPerson = 824, placePerson = 391, moveTemplate = 390, countStars = 702, readFrontierByte = 484, rankTowerStreak = 480, clearFactoryStreak = 709, clearHallStreak = 721, clearCastleStreak = 725, clearArcadeStreak = 732, pickWarps = 645, timeOfDay = 438, addPerson = 100, warpPlayer = 190, setTemplateMovement = 392, nothing505 = 505, countFitBut = 411, stopMusic = 81, setTemplateFacing = 393, randomBelow = 439, randomBelowToo = 440, giveDexGenders = 556, clockPassed = 803, showMessageBy = 45, anyVirus = 281, clearCompanion = 354, moveWarp = 394, playOnPlayer7 = 87, fadeMusic = 84, unfadeMusic = 85, resetSpecialSlot = 754, recordUsed = 302, checkHeaps = 787, restartMusic = 82, menuFromRight = 826, menuFromBottom = 827, markSpot = 812, openShop = 328, openBadgeShop = 327, setUpMenu = 64, setUpOwnMenu = 65, addOption = 66, addValuesOption = 669, showMenu = 67, setFlagNamed = 34, isMachine = 127, itemPocket = 128, healParty = 334, hasBadge = 347, giveBadge = 348, addScore = 608, addScoreToo = 778, timedRun = 595, openBattlePointsShop = 728, setEventMark = 624, moveSign = 395, bufferAccessory = 609, bike = 200, weekday = 564, hour = 616, bufferLook = 217, bufferLooks = 340, lookClass = 341, setLook = 342, lookId = 668, bufferClass = 836, clearBuffer = 838, hatchedCount = 410, keepPerson = 108, loadTrade = 550, tradeWanted = 552, makeTrade = 553, endTrade = 554, openPartyPick = 677, partyPick = 403, firstNotEgg = 583, friendship = 441, wildBattle = 701, storeRoom = 133, section12Count = 586, resetGym = 713, turnGym = 714, bufferMemberSpecies = 208, bufferAppName = 215, bufferFloor = 839, bufferAccessoryWithArticle = 835, partyHasSpecies = 448, makeFocus = 102, dropFocus = 103, raisePeople = 817, unshowRaised = 818, giveEgg = 151, notPlayersMember = 409, countRecord = 485, recordMember = 696, nameMember = 187, openPlainPick = 401, resetLift = 369, resetWater = 367, pressWaterSwitch = 368, setUpLift = 603, rideLift = 604, clearMapBlock = 372, badgeCount = 349, seenCount = 288, onBicycle = 199, previousZone = 512, floorFrom = 284, openMoneyBox = 114, closeMoneyBox = 115, redrawMoneyBox = 116, openCoinBox = 117, closeCoinBox = 118, redrawCoinBox = 119, setRespawn = 332, photoUsed = 303, hasMoney = 113, eggWaiting = 447, freeBoxSlots = 594, visitMarsh = 514, marshCatches = 795, condition = 641, openGoodsShop = 329, openShop330 = 330, drawWeather = 717, propAnimation = 572, shake = 671, undergroundCountA = 659, undergroundCountB = 646, undergroundCountC = 647, undergroundCountD = 648, storeVisits = 638,
						zoneNumber = 513, healMachine = 571, playCry = 76, holdPeople = 96, releasePeople = 97, facePlayer = 104,
						bufferPlayerName = 205, bufferItem = 209, bufferItemWithArticle = 828, bufferMachineMove = 211, bufferPocket = 210, isPlate = 679, getGender = 333, getStartedIndex = 228,
						callScript = 20, endCalled = 21, getMovement = 685,
						bufferRivalName = 206, getDoubleTrainer = 233, move = 94, waitMoves = 95,
						trainerMusic = 234, canFightDouble = 238,
						trainerBattle = 229, firstTrainerBattle = 239, partnerBattle = 672, whiteOut = 235, giveAccessory = 466, giveBackdrop = 469, notLost = 236, notWonOrCaught = 237, notCaught = 700, extraSaveMade = 727, clearPersonBit = 433, setPersonBit = 434, setUpTram = 526, tramAt = 528, setUpWalkways = 373, turnWalkways = 374, giratinaForms = 808, waitKeyOrWay = 50, hasSpecies = 610, hasEventMember = 811, setUpOwnMenuToo = 69, makeExtraSave = 726, hasBadEgg = 695, closeField = 504, addToRecord = 821, bufferPaddedNumber = 757, rideTram = 527, sail = 573, showRecords = 437, unownSeenCount = 644, showFrontierRecord = 712, showTowerRecord = 473, showOtherGlyphs = 621, hallSpeciesCount = 805, transferFull = 596, setEscapePoint = 693, bufferBackdrop = 627, percentRoll = 658, playerPlace = 791, startRoamer = 540, stopSound = 74, plantBerry = 387, showMessageAtOnce = 43, atTarget = 651, clearFlag614 = 614, treePose = 388, ballCapsules = 169, townMapView = 170, overlay121 = 800, cardPick = 738, mysteryGift = 574, setReturnPoint = 283, floorBox = 285, orbsBack = 797, showMenuInColumns = 72, showTalkerMessage = 524, setMapBlockBits = 371, screenEffect = 525, phraseScreen = 782, contestRecord = 278, unnamed634 = 634, geonet = 517, phraseInterview = 165, hatch = 428, fieldNibble = 735, autograph = 299, specialWildBattle = 792, startPropRounds = 606, parkPropRounds = 607, addListedPerson = 785, removeListedPerson = 786,
						showBoard = 54, buildBoard = 55, boardRequest = 56, waitBoard = 57, boardPage = 58, leaveSign = 59, yesNo = 62,
						settleTalker = 523,
						openWindow = 51, trainerLine = 230, trainerKinds = 231, otherTrainerKinds = 232,
						waitSound = 75, waitCry = 77, playJingle = 78, waitJingle = 79;
// A command with no meaning yet (3 operand bytes).
constexpr std::uint16_t unknown = 593;  // 3 operand bytes, no meaning yet

// A script file under construction: entries first, then commands, with labels patched once known.
struct Builder {
	Blob b;
	std::vector<std::size_t> entrySlots;
	std::map<std::size_t, std::string> fixups;  // offset of a 4-byte relative operand -> label
	std::map<std::string, std::size_t> labels;

	explicit Builder(std::size_t entries) {
		for (std::size_t i = 0; i < entries; ++i) {
			entrySlots.push_back(b.size());
			test::append32(b, 0);
		}
		test::append16(b, 0xFD13);
	}
	void entry(std::size_t i) { test::put32(b, entrySlots[i], static_cast<std::uint32_t>(b.size() - entrySlots[i] - 4)); }
	void label(const std::string &name) { labels[name] = b.size(); }
	Builder &op(std::uint16_t id) {
		test::append16(b, id);
		return *this;
	}
	Builder &u8(std::uint8_t v) {
		b.push_back(v);
		return *this;
	}
	Builder &u16(std::uint16_t v) {
		test::append16(b, v);
		return *this;
	}
	Builder &to(const std::string &name) {
		fixups[b.size()] = name;
		test::append32(b, 0);
		return *this;
	}
	Blob done() {
		for (const auto &[at, name] : fixups) {
			test::put32(b, at, static_cast<std::uint32_t>(static_cast<std::int64_t>(labels.at(name)) -
															static_cast<std::int64_t>(at + 4)));
		}
		return b;
	}
};

script::Files one(const Blob &file) {
	return [&file](std::uint16_t n) -> rom::Result<rom::Bytes> {
		if (n != 0) {
			return std::unexpected(rom::Error{"no such file"});
		}
		return rom::Bytes(file);
	};
}

// Starts entry `entry` of `file` on `s` and steps until no context is left, or the first error.
script::Result<void> runAll(script::ScriptState &s, const Blob &file, std::uint16_t entry = 0,
							const script::Commands &commands = script::Commands::engine()) {
	if (auto r = script::start(s, one(file), {0, 0, entry}); !r) {
		return r;
	}
	for (int frame = 0; frame < 100 && !s.contexts.empty(); ++frame) {
		if (auto r = script::step(s, commands, one(file)); !r) {
			return r;
		}
	}
	return {};
}

void variablesAndFlags() {
	script::ScriptState s;
	PT_CHECK(script::setVariable(s, 0x4000, 7));
	PT_CHECK(script::setVariable(s, 0x411F, 8));
	PT_CHECK(script::setVariable(s, 0x800D, 9));
	PT_CHECK(!script::setVariable(s, 0x4120, 1));
	PT_CHECK(!script::setVariable(s, 0x800E, 1));
	PT_CHECK(!script::setVariable(s, 0x3FFF, 1));
	PT_CHECK(script::variable(s, 0x4000) == 7 && script::variable(s, 0x800D) == 9);
	PT_CHECK(script::value(s, 0x3FFF) == 0x3FFF && script::value(s, 0x411F) == 8);
	PT_CHECK(!script::value(s, 0x7000));

	PT_CHECK(script::setFlag(s, 0, true));
	PT_CHECK(script::flag(s, 0) == false);
	PT_CHECK(script::setFlag(s, 2911, true) && script::flag(s, 2911) == true);
	PT_CHECK(script::setFlag(s, 0x403F, true) && script::flag(s, 0x403F) == true);
	PT_CHECK(script::flag(s, 0x403E) == false);
	PT_CHECK(script::setFlag(s, 0x403F, false) && script::flag(s, 0x403F) == false);
	PT_CHECK(!script::setFlag(s, 2912, true) && !script::flag(s, 0x4040));
}

void saveAndLoad() {
	script::ScriptState s;
	PT_CHECK(script::setVariable(s, 0x4005, 1234));
	PT_CHECK(script::setVariable(s, 0x8003, 77));
	PT_CHECK(script::setFlag(s, 100, true));
	PT_CHECK(script::setFlag(s, 0x4001, true));
	script::Context c;
	c.file = 3;
	c.messages = 4;
	c.entry = 5;
	c.position = 0x123;
	c.stack = {10, 20};
	c.compare = script::Compare::Greater;
	c.wait = 6;
	c.until = script::Until::Leave;
	c.answer = 0x4080;
	s.contexts = {c, script::Context{}};
	s.sounds = {1500, 7};
	s.cries = {25};
	s.items = {script::ItemChange{17, 3, false}, script::ItemChange{4, 1, true}};
	s.removed = {3, 0};
	s.message = script::Message{12, 3, true};
	s.held = true;
	s.turnToPlayer = true;
	s.buffers[4] = script::Text::PlayerName;
	s.buffers[1] = script::Text::RivalName;
	s.gender = 1;
	s.number = 3005;
	s.calling = true;
	s.moves = {script::MoveRequest{4, {{12, 2}, {1, 1}}}, script::MoveRequest{255, {}}};
	s.moving = 3;
	s.trainerMusic = 300;
	s.battle = script::BattleRequest{5, 9, 14};
	s.battleResult = 2;
	s.windowOpen = true;
	s.board = script::Board{1, 7, 3, 2};
	s.settleTalker = true;
	s.turnPlayer = 2;
	s.choice = 1;
	s.fade = script::Fade{true, true, 4, 2, 9};
	s.heal = true;
	s.playerChanges = 0x101;
	s.playerChange = 0x100;
	s.healMachine = 3;
	s.playing = {0, 0, 5, 0, script::kEndless, 0, 0, 9};
	s.soundCycles = 1234;
	s.jingleWait = 15;
	s.musicPaused = true;
	s.musicStopped = true;
	s.music = 1098;
	s.section12Mark = true;
	s.lift = true;
	s.placements = {{0, 6, 0, 7, 3}, {255, 1, 2, 3, 0}};
	s.templateMoves = {{0, 6, 7}, {3, 0, 0, script::TemplateMove::What::Movement, 15}};
	s.warpChanges = {{1, 273}, {3, 270}};
	s.warpMoves = {{1, 7, 9}, {20, 0, 0xFFFF}};
	s.additions = {{0, 0}, {4, 2}};
	s.fieldSeed = 0x12345678;
	s.shop = script::Shop{false, 8};
	s.goodsShop = script::GoodsShop{2, 6};
	s.tramStop = 1;
	s.walkways = script::Walkways{2, 3, script::WalkwayTurn{2, 65}};
	s.giratinaForms = script::GiratinaForms::Other;
	s.listedPeople = {{131, false}, {130, true}};
	s.peopleShown = {{3, false}, {3, true}};
	s.escapePoint = script::EscapePoint{266, 762, 714};
	s.roamersStarted = {3, 4, 5};
	s.soundsStopped = {0x5DC};
	s.berriesPlanted = {1, 64};
	s.treePose = script::kTreePoseUsual;
	s.screen = script::Screen::CardPick;
	s.mysteryGiftGiven = true;
	s.returnPoint = script::ReturnPoint{11, 2, 18, 2, 1};
	s.floorBox = script::FloorBox{20, 1, 0x40CE, 0x40CE};
	s.orbsBack = true;
	s.warpTo = script::WarpTo{411, 5, 6, 3};
	s.sail = script::Sail{3, 3, 288, 100, 502};
	s.recordsScreen = 5;
	s.frontierRecord = script::FrontierRecord{1, 6, 9};
	s.towerRecord = script::TowerRecord{1, 0x105};
	s.menu = script::Menu{20, 1, 1, true, 0x8004, 361, {{0, 7}, {1, 9}}, true, 3, true, false};
	s.journal = {0x10, 0x50013, 0, 0};
	s.group1[0] = script::Record{1, 3, {}, 0, 0};
	s.kindBytes = {0, 5, 0, 0, 1, 0};
	s.group2[1] = script::Record{6, 2, {4, 1, 1, 26}, 5, 1};
	s.buffers[2] = script::Text::ItemWithArticle;
	s.bufferValues[2] = 17;
	auto bytes = script::save(s);
	auto back = script::load(bytes);
	PT_CHECK(back && *back == s);
	s.message.reset();
	PT_CHECK(script::load(script::save(s)) == s);

	for (std::size_t cut = 0; cut < bytes.size(); cut += 7) {
		PT_CHECK(!script::load(std::span(bytes).first(cut)));
	}
	auto damaged = bytes;
	damaged[20] ^= 1;
	PT_CHECK(!script::load(damaged));
	auto other = bytes;
	other[4] = 200;  // another version, with a checksum that matches it
	std::uint32_t h = 2166136261u;
	for (std::size_t i = 0; i + 4 < other.size(); ++i) {
		h = (h ^ other[i]) * 16777619u;
	}
	test::put32(other, other.size() - 4, h);
	PT_CHECK(!script::load(other));
}

// Variables, a comparison, a jump-if, flags, a call-if into a subroutine and back.
void flow() {
	Builder f(2);
	f.entry(0);
	f.op(setNumber).u16(0x4000).u16(5);
	f.op(setNumber).u16(0x4001).u16(3);
	f.op(add).u16(0x4000).u16(0x4001);  // 8
	f.op(add).u16(0x4000).u16(2);  // 10: a plain number
	f.op(subtract).u16(0x4000).u16(1);  // 9
	f.op(compareNumber).u16(0x4000).u16(9);
	f.op(cmd::jumpIf).u8(1).to("equal");
	f.op(cmd::end);
	f.label("equal");
	f.op(setFlag).u16(7);
	f.op(testFlag).u16(7);
	f.op(cmd::callIf).u8(1).to("sub");
	f.op(clearFlag).u16(7);
	f.op(compareVariables).u16(0x4000).u16(0x8000);
	f.op(cmd::jumpIf).u8(5).to("wrong");  // not equal: the subroutine made them equal
	f.op(cmd::jump).to("last");
	f.label("wrong");
	f.op(setNumber).u16(0x4002).u16(1);
	f.label("last");
	f.op(cmd::end);
	f.label("sub");
	f.op(setValue).u16(0x8000).u16(0x4000);
	f.op(copy).u16(0x8001).u16(0x8000);
	f.op(cmd::back);
	f.entry(1);
	f.op(setFlagAt).u16(0x4001);  // flag 1360 + 3
	f.op(testFlagAt).u16(3);
	f.op(cmd::end);
	const Blob file = f.done();

	script::ScriptState s;
	auto r = runAll(s, file);
	PT_CHECK(r);
	if (!r) {
		std::fprintf(stderr, "flow: %s\n", r.error().message.c_str());
	}
	PT_CHECK(s.contexts.empty());
	PT_CHECK(script::variable(s, 0x4000) == 9 && script::variable(s, 0x8000) == 9 && script::variable(s, 0x8001) == 9);
	PT_CHECK(script::variable(s, 0x4002) == 0);
	PT_CHECK(script::flag(s, 7) == false);

	PT_CHECK(script::start(s, one(file), {0, 0, 1}));
	auto commands = script::Commands::engine();
	PT_CHECK(script::run(s, commands, one(file), {}, 0, file) == script::Flow::End);
	PT_CHECK(script::flag(s, 1363) == true && s.contexts[0].compare == script::Compare::Equal);

	// Each condition against each comparison result.
	const std::uint8_t expect[6][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 1, 0}, {0, 1, 1}, {1, 0, 1}};
	for (std::uint8_t cond = 0; cond < 6; ++cond) {
		for (std::uint16_t v = 4; v <= 6; ++v) {
			Builder g(1);
			g.entry(0);
			g.op(setNumber).u16(0x4000).u16(v);
			g.op(compareNumber).u16(0x4000).u16(5);
			g.op(cmd::jumpIf).u8(cond).to("taken");
			g.op(cmd::end);
			g.label("taken");
			g.op(setNumber).u16(0x4001).u16(1);
			g.op(cmd::end);
			const Blob gf = g.done();
			script::ScriptState t;
			PT_CHECK(runAll(t, gf));
			PT_CHECK(script::variable(t, 0x4001) == expect[cond][v - 4]);
		}
	}

	// 73 asks for a sound: a number as it stands, or a variable's value.
	Builder snd(1);
	snd.entry(0);
	snd.op(setNumber).u16(0x4010).u16(1502);
	snd.op(playSound).u16(1500);
	snd.op(playSound).u16(0x4010);
	snd.op(cmd::end);
	const Blob sf = snd.done();
	script::ScriptState heard;
	PT_CHECK(runAll(heard, sf));
	PT_CHECK(heard.sounds == (std::vector<std::uint16_t>{1500, 1502}));

	// 76 asks for a cry by species, a number or a variable's value; its second operand is not used.
	Builder cry(1);
	cry.entry(0);
	cry.op(setNumber).u16(0x4010).u16(54);
	cry.op(playCry).u16(25).u16(7);
	cry.op(playCry).u16(0x4010).u16(0);
	cry.op(cmd::end);
	const Blob cf = cry.done();
	script::ScriptState cried;
	PT_CHECK(runAll(cried, cf));
	PT_CHECK(cried.cries == (std::vector<std::uint16_t>{25, 54}) && cried.sounds.empty());

	// 333 gives the gender; 205 and 206 name buffer n as the player's or the rival's name; a buffer past those kept is
	// an error.
	Builder g(2);
	g.entry(0);
	g.op(getGender).u16(0x800C);
	g.op(bufferPlayerName).u8(4);
	g.op(bufferRivalName).u8(1);
	g.op(bufferItem).u8(2).u16(17);
	g.op(bufferItemWithArticle).u8(3).u16(0x800C);
	g.op(bufferMachineMove).u8(5).u16(328);
	g.op(bufferPocket).u8(6).u16(3);
	g.op(cmd::end);
	g.entry(1);
	g.op(bufferPlayerName).u8(8);
	g.op(cmd::end);
	const Blob gf = g.done();
	script::ScriptState girl;
	girl.gender = 1;
	PT_CHECK(runAll(girl, gf));
	PT_CHECK(script::variable(girl, 0x800C) == 1 && girl.buffers[4] == script::Text::PlayerName);
	PT_CHECK(girl.buffers[1] == script::Text::RivalName);
	// 209 and 828 name buffer n as an item's name, plain or with its article, the item a value.
	PT_CHECK(girl.buffers[2] == script::Text::ItemName && girl.bufferValues[2] == 17);
	PT_CHECK(girl.buffers[3] == script::Text::ItemWithArticle && girl.bufferValues[3] == 1);
	PT_CHECK(girl.buffers[5] == script::Text::MachineMove && girl.bufferValues[5] == 328);
	PT_CHECK(girl.buffers[6] == script::Text::PocketName && girl.bufferValues[6] == 3);
	PT_CHECK(girl.buffers[0] == script::Text::None);
	script::ScriptState past;
	PT_CHECK(!runAll(past, gf, 1));

	// 228 counts the started number within its range: less 2999 below 5000, less 4999 from 5000, wrapping.
	Builder n(1);
	n.entry(0);
	n.op(getStartedIndex).u16(0x8004);
	n.op(cmd::end);
	const Blob nf = n.done();
	for (const auto &[number, want] : {std::pair<std::uint16_t, std::uint16_t>{1, 62538}, {3005, 6}, {4999, 2000},
									  {5000, 1}, {6000, 1001}}) {
		script::ScriptState e;
		e.number = number;
		PT_CHECK(runAll(e, nf));
		PT_CHECK(script::variable(e, 0x8004) == want && e.number == number);
	}

	// 20 starts a common script, which runs in the same frame, and the caller waits until that script runs 21; a
	// called script that ends without 21 leaves the caller waiting; a zone's own number is an error.
	Builder caller(3);
	caller.entry(0);
	caller.op(callScript).u16(2001);
	caller.op(playCry).u16(25).u16(0);
	caller.op(cmd::end);
	caller.entry(1);
	caller.op(callScript).u16(2000);
	caller.op(playCry).u16(25).u16(0);
	caller.op(cmd::end);
	caller.entry(2);
	caller.op(callScript).u16(1999);
	caller.op(cmd::end);
	Builder common(2);
	common.entry(0);
	common.op(cmd::end);
	common.entry(1);
	common.op(playCry).u16(54).u16(0);
	common.op(waitPress);
	common.op(endCalled);
	common.op(cmd::end);
	const Blob callerFile = caller.done(), commonFile = common.done();
	const script::Files both = [&](std::uint16_t member) -> rom::Result<rom::Bytes> {
		if (member == 0)
			return rom::Bytes(callerFile);
		if (member == 211)
			return rom::Bytes(commonFile);
		return std::unexpected(rom::Error{"no such file"});
	};
	script::ScriptState called;
	PT_CHECK(script::start(called, both, {0, 0, 0}));
	PT_CHECK(script::step(called, commands, both));
	PT_CHECK(called.contexts.size() == 2 && called.calling && called.contexts[1].file == 211);
	PT_CHECK(called.cries == std::vector<std::uint16_t>{54});
	PT_CHECK(script::step(called, commands, both, {false, true, false}));  // 21 and the end; the caller still waits
	PT_CHECK(called.contexts.size() == 1 && !called.calling && called.cries == std::vector<std::uint16_t>{54});
	// The caller goes on 4 frames after the 21 (tools/harness/script_waitframes.py).
	for (int frame = 1; frame < 4; ++frame) {
		PT_CHECK(script::step(called, commands, both));
		PT_CHECK(called.cries == std::vector<std::uint16_t>{54});
	}
	PT_CHECK(script::step(called, commands, both));
	PT_CHECK(called.contexts.empty() && (called.cries == std::vector<std::uint16_t>{54, 25}));
	script::ScriptState stuck;
	PT_CHECK(script::start(stuck, both, {0, 0, 1}));
	for (int frame = 0; frame < 10; ++frame)
		PT_CHECK(script::step(stuck, commands, both));
	PT_CHECK(stuck.contexts.size() == 1 && stuck.calling && stuck.cries.empty());
	script::ScriptState own;
	PT_CHECK(script::start(own, both, {0, 0, 2}));
	PT_CHECK(!script::step(own, commands, both));

	// 685 puts the movement code of the person the second operand names (looked up) into the first, 0 for no one,
	// and fails where no field answers.
	Builder mv(1);
	mv.entry(0);
	mv.op(getMovement).u16(0x8001).u16(0x800D);
	mv.op(getMovement).u16(0x8002).u16(77);
	mv.op(cmd::end);
	const Blob mvf = mv.done();
	const script::Input field{false, false, false, [](std::uint16_t who) -> std::optional<std::uint16_t> {
		if (who == 3)
			return std::uint16_t{51};
		return std::nullopt;
	}};
	script::ScriptState moved;
	PT_CHECK(script::setVariable(moved, 0x800D, 3) && script::setVariable(moved, 0x8002, 9));
	PT_CHECK(script::start(moved, one(mvf), {0, 0, 0}) && script::step(moved, commands, one(mvf), field));
	PT_CHECK(moved.contexts.empty() && script::variable(moved, 0x8001) == 51 && script::variable(moved, 0x8002) == 0);
	script::ScriptState nowhere;
	PT_CHECK(script::start(nowhere, one(mvf), {0, 0, 0}) && !script::step(nowhere, commands, one(mvf)));

	// 233 gives 1 when the trainer the event's number names has a non-zero battle kind word, 0 when it is zero, and
	// fails past the trainers or where no trainer data is given.
	Builder tk(1);
	tk.entry(0);
	tk.op(getDoubleTrainer).u16(0x8004);
	tk.op(cmd::end);
	const Blob tkf = tk.done();
	const script::Input withTrainers{false, false, false, {}, [](std::uint16_t index) -> std::optional<std::uint32_t> {
		if (index > 20)
			return std::nullopt;
		return index == 15 ? 2u : 0u;
	}};
	for (const auto &[number, want] : {std::pair<std::uint16_t, int>{3014, 1}, {5014, 1}, {3013, 0}, {3020, -1}}) {
		script::ScriptState e;
		e.number = number;
		PT_CHECK(script::start(e, one(tkf), {0, 0, 0}));
		const auto stepped = script::step(e, commands, one(tkf), withTrainers);
		PT_CHECK(want < 0 ? !stepped : stepped && script::variable(e, 0x8004) == want);
	}
	script::ScriptState noData;
	noData.number = 3014;
	PT_CHECK(script::start(noData, one(tkf), {0, 0, 0}) && !script::step(noData, commands, one(tkf)));

	// 234 asks for a trainer's music (the operand looked up) and goes on.
	Builder mu(1);
	mu.entry(0);
	mu.op(setNumber).u16(0x8004).u16(14);
	mu.op(trainerMusic).u16(0x8004);
	mu.op(cmd::end);
	script::ScriptState sung;
	PT_CHECK(runAll(sung, mu.done()) && sung.trainerMusic == 14);

	// 238 gives 1 when two or more of the party can fight, else 0, and fails where no party is given.
	Builder fd(1);
	fd.entry(0);
	fd.op(canFightDouble).u16(0x8004);
	fd.op(cmd::end);
	const Blob fdf = fd.done();
	for (const auto &[count, want] : {std::pair<int, int>{0, 0}, {1, 0}, {2, 1}, {6, 1}}) {
		script::ScriptState e;
		script::Input party;
		party.fighters = static_cast<std::uint8_t>(count);
		PT_CHECK(script::start(e, one(fdf), {0, 0, 0}) && script::step(e, commands, one(fdf), party));
		PT_CHECK(script::variable(e, 0x8004) == want && e.contexts.empty());
	}
	script::ScriptState noParty;
	PT_CHECK(script::start(noParty, one(fdf), {0, 0, 0}) && !script::step(noParty, commands, one(fdf)));

	// 229, 672 and 239 ask for a battle and wait until it is over; 236 and 237 then read how it ended.
	for (const auto &[made, want] :
		 {std::pair<int, script::BattleRequest>{229, {5, 7, 14}}, {672, {5, 9, 14}}, {239, {1, 0, 0}}}) {
		Builder bt(1);
		bt.entry(0);
		bt.op(setNumber).u16(0x8004).u16(5);
		if (made == 229)
			bt.op(trainerBattle).u16(0x8004).u16(14);
		else if (made == 672)
			bt.op(partnerBattle).u16(9).u16(0x8004).u16(14);
		else
			bt.op(firstTrainerBattle);
		bt.op(notLost).u16(0x8005);
		bt.op(notWonOrCaught).u16(0x8006);
		bt.op(cmd::end);
		const Blob btf = bt.done();
		script::ScriptState e;
		script::Input withPartner;
		withPartner.partner = 7;
		PT_CHECK(script::start(e, one(btf), {0, 0, 0}) && script::step(e, commands, one(btf), withPartner));
		PT_CHECK(e.battle == want && e.contexts.size() == 1);
		PT_CHECK(script::step(e, commands, one(btf), withPartner) && e.contexts.size() == 1);
		e.battle.reset();
		e.battleResult = 2;
		PT_CHECK(script::step(e, commands, one(btf), withPartner) && e.contexts.empty());
		PT_CHECK(script::variable(e, 0x8005) == 0 && script::variable(e, 0x8006) == 1);
	}
	for (const auto &[result, notLostWant, otherWant] :
		 {std::tuple{0u, 1, 1}, {1u, 1, 0}, {2u, 0, 1}, {3u, 0, 1}, {4u, 1, 0}, {5u, 1, 1}}) {
		Builder rd(1);
		rd.entry(0);
		rd.op(notLost).u16(0x8005);
		rd.op(notWonOrCaught).u16(0x8006);
		rd.op(cmd::end);
		script::ScriptState e;
		e.battleResult = result;
		PT_CHECK(runAll(e, rd.done()) && script::variable(e, 0x8005) == notLostWant && script::variable(e, 0x8006) == otherWant);
	}
	// 700 gives 0 when the result is 4, else 1, and the script goes on a frame later
	// (tools/harness/script_not_caught.py).
	for (std::uint32_t result = 0; result < 6; ++result) {
		Builder nc(1);
		nc.entry(0);
		nc.op(notCaught).u16(0x8005).op(setNumber).u16(0x8006).u16(1).op(cmd::end);
		const Blob ncf = nc.done();
		script::ScriptState e;
		e.battleResult = result;
		PT_CHECK(script::start(e, one(ncf), {0, 0, 0}) && script::step(e, commands, one(ncf), {}));
		PT_CHECK(script::variable(e, 0x8005) == (result == 4 ? 0 : 1) && script::variable(e, 0x8006) == 0);
		PT_CHECK(script::step(e, commands, one(ncf), {}) && e.contexts.empty() && script::variable(e, 0x8006) == 1);
	}
	// 727 gives bit 0 of save section 10 + 0x74D, in the same frame; with no save it stops the script
	// (tools/harness/script_save_bit.py).
	{
		Builder xb(1);
		xb.entry(0);
		xb.op(extraSaveMade).u16(0x8005).op(cmd::end);
		const Blob xf = xb.done();
		for (const bool made : {false, true}) {
			script::Input in;
			in.extraSaveMade = made;
			script::ScriptState e;
			PT_CHECK(script::start(e, one(xf), {0, 0, 0}) && script::step(e, commands, one(xf), in));
			PT_CHECK(e.contexts.empty() && script::variable(e, 0x8005) == (made ? 1 : 0));
		}
		script::ScriptState bare;
		PT_CHECK(script::start(bare, one(xf), {0, 0, 0}) && !script::step(bare, commands, one(xf), {}));
	}

	// 434 asks the field to hide a person (by id, a value) and 433 to show one, in order, in the same frame
	// (tools/harness/script_person_bit.py); past kPeopleShown asked at once is refused.
	{
		Builder pb(1);
		pb.entry(0);
		pb.op(setNumber).u16(0x8004).u16(3);
		pb.op(setPersonBit).u16(0x8004).op(clearPersonBit).u16(3).op(setNumber).u16(0x8005).u16(1).op(cmd::end);
		const Blob pbf = pb.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(pbf), {0, 0, 0}) && script::step(e, commands, one(pbf), {}));
		PT_CHECK(e.contexts.empty() && script::variable(e, 0x8005) == 1);
		PT_CHECK((e.peopleShown == std::vector<script::PersonShown>{{3, false}, {3, true}}));
		Builder pm(1);
		pm.entry(0);
		for (std::size_t k = 0; k <= script::kPeopleShown; ++k) {
			pm.op(setPersonBit).u16(1);
		}
		pm.op(cmd::end);
		const Blob pmf = pm.done();
		script::ScriptState full;
		PT_CHECK(script::start(full, one(pmf), {0, 0, 0}) && !script::step(full, commands, one(pmf), {}));
	}
	// 74 asks whoever plays sounds to stop one (a value) and quiets its player, in the same frame
	// (tools/harness/script_stop_sound.py).
	{
		Builder sb(1);
		sb.entry(0);
		sb.op(setNumber).u16(0x8004).u16(0x5DC).op(stopSound).u16(0x8004).op(cmd::end);
		const Blob stopf = sb.done();
		script::ScriptState ss;
		ss.playing[2] = 500;
		script::Input in;
		in.soundOf = [](std::uint16_t) -> rom::Result<std::optional<script::SoundLength>> {
			return script::SoundLength{2, 100};
		};
		PT_CHECK(script::start(ss, one(stopf), {0, 0, 0}) && script::step(ss, commands, one(stopf), in) && ss.contexts.empty());
		PT_CHECK((ss.soundsStopped == std::vector<std::uint16_t>{0x5DC}) && ss.playing[2] == 0);
		PT_CHECK(script::load(script::save(ss)) == ss);
	}
	// 283 asks whoever keeps the save for a return point of five values, in the same frame
	// (tools/harness/script_return_point.py).
	{
		Builder rb(1);
		rb.entry(0);
		rb.op(setNumber).u16(0x8004).u16(18).op(setReturnPoint).u16(11).u16(2).u16(0x8004).u16(2).u16(1).op(cmd::end);
		const Blob returnFile = rb.done();
		script::ScriptState rs;
		PT_CHECK(script::start(rs, one(returnFile), {0, 0, 0}) && script::step(rs, commands, one(returnFile), {}));
		PT_CHECK(rs.contexts.empty() && (rs.returnPoint == script::ReturnPoint{11, 2, 18, 2, 1}));
		PT_CHECK(script::load(script::save(rs)) == rs);
	}
	// 285 opens the floor box at x and y for the drawing and goes on in the same frame (tools/harness/script_floor_box.py).
	{
		Builder fb(1);
		fb.entry(0);
		fb.op(floorBox).u8(20).u8(1).u16(0x40CE).u16(7).op(cmd::end);
		const Blob boxFile = fb.done();
		script::ScriptState fs;
		PT_CHECK(script::start(fs, one(boxFile), {0, 0, 0}) && script::step(fs, commands, one(boxFile), {}));
		PT_CHECK(fs.contexts.empty() && (fs.floorBox == script::FloorBox{20, 1, 0x40CE, 7}));
		PT_CHECK(script::variable(fs, 0x40CE) == 0xEEEE);
	}
	// 797 puts the party's Griseous Orbs (112) in the bag and asks for the forms back; a bag with no room for them all
	// sets 0xFF and changes nothing (tools/harness/script_orb_back.py).
	{
		constexpr std::uint16_t kOrb = 112, kResult = 0x4080;
		Builder ob(1);
		ob.entry(0);
		ob.op(orbsBack).u16(kResult).op(cmd::end);
		const Blob orbFile = ob.done();
		const auto orbsRun = [&](std::vector<std::uint16_t> held, std::uint16_t room, int *frames) {
			script::Input in;
			in.partyHeldItems = std::move(held);
			in.itemRoom = [room](std::uint16_t, std::uint16_t count, std::span<const script::ItemChange>) -> rom::Result<bool> {
				return count <= room;
			};
			script::ScriptState os;
			PT_CHECK(script::setVariable(os, kResult, 0x1234) && script::start(os, one(orbFile), {0, 0, 0}));
			*frames = 0;
			while (!os.contexts.empty() && *frames < 4 && script::step(os, commands, one(orbFile), in)) {
				++*frames;
			}
			return os;
		};
		int frames = 0;
		const auto orbsMoved = orbsRun({487, kOrb, 0, kOrb}, 2, &frames);
		PT_CHECK(orbsMoved.contexts.empty() && frames == 2 && orbsMoved.orbsBack == true && script::variable(orbsMoved, kResult) == 0);
		PT_CHECK((orbsMoved.items == std::vector<script::ItemChange>{{kOrb, 2, false}}));
		const auto none = orbsRun({0, 5}, 0, &frames);
		PT_CHECK(none.contexts.empty() && frames == 1 && none.orbsBack == false && none.items.empty());
		const auto full = orbsRun({kOrb, kOrb}, 1, &frames);
		PT_CHECK(full.contexts.empty() && frames == 1 && !full.orbsBack && full.items.empty());
		PT_CHECK(script::variable(full, kResult) == 0xFF);
		script::ScriptState orbsNoParty;
		PT_CHECK(script::start(orbsNoParty, one(orbFile), {0, 0, 0}) && !script::step(orbsNoParty, commands, one(orbFile), {}));
	}
	// 574's modes read the waiting Mystery Gift from Input, write their variables and go on at once; 4 asks for the gift
	// to be given; with none waiting, mode 3 is refused (tools/harness/script_mystery_gift.py).
	{
		Builder gb(1);
		gb.entry(0);
		gb.op(mysteryGift).u16(0).op(mysteryGift).u16(1).u16(0x4080).op(mysteryGift).u16(2).u16(0x4081);
		gb.op(mysteryGift).u16(3).u16(0x4082).op(mysteryGift).u16(5).u16(0x4083).u16(0x4084);
		gb.op(mysteryGift).u16(6).u16(0x4085).u16(0x4086).op(mysteryGift).u16(4).op(mysteryGift).u16(7).op(cmd::end);
		const Blob giftFile = gb.done();
		script::ScriptState gs;
		script::Input in;
		in.mysteryGift = script::MysteryGift{3, true, 379, 9, 379, 5};
		PT_CHECK(script::start(gs, one(giftFile), {0, 0, 0}) && script::step(gs, commands, one(giftFile), in) && gs.contexts.empty());
		const std::array<std::uint16_t, 7> want{1, 3, 1, 379, 9, 379, 5};
		for (std::uint16_t k = 0; k < want.size(); ++k) {
			PT_CHECK(script::variable(gs, static_cast<std::uint16_t>(0x4080 + k)).value_or(0xFFFF) == want[k]);
		}
		PT_CHECK(gs.mysteryGiftGiven && script::load(script::save(gs)) == gs);
		Builder nb(1);
		nb.entry(0);
		nb.op(mysteryGift).u16(1).u16(0x4080).op(mysteryGift).u16(3).u16(0x4081).op(cmd::end);
		const Blob noGiftFile = nb.done();
		script::ScriptState ns;
		in.mysteryGift = script::MysteryGift{};
		PT_CHECK(script::start(ns, one(noGiftFile), {0, 0, 0}) && !script::step(ns, commands, one(noGiftFile), in));
		Builder bad(1);
		bad.entry(0);
		bad.op(mysteryGift).u16(9).op(cmd::end);
		script::ScriptState none;
		PT_CHECK(!runAll(none, bad.done()));
	}
	// 800's screen counts its frames and the runner ends it itself: the script goes on 266 frames after 800
	// (tools/harness/script_screens.py).
	{
		Builder sb(1);
		sb.entry(0);
		sb.op(overlay121).op(cmd::end);
		const Blob screenFile = sb.done();
		script::ScriptState ss;
		PT_CHECK(script::start(ss, one(screenFile), {0, 0, 0}) && script::step(ss, commands, one(screenFile), {}));
		int frame = 1;
		for (; frame < 400 && !ss.contexts.empty(); ++frame) {
			PT_CHECK(script::step(ss, commands, one(screenFile), {}));
			PT_CHECK(ss.contexts.empty() || ss.screenFrames == frame);
		}
		PT_CHECK(frame - 1 == script::kTimedScreenFrames && !ss.screen);
	}
	// The screen commands with no operands open their screen and wait until it is left (game-scripts.md, Screens).
	for (const auto &[op, screen] : {std::pair{ballCapsules, script::Screen::BallCapsules},
									 std::pair{townMapView, script::Screen::TownMapView},
									 std::pair{overlay121, script::Screen::Overlay121},
									 std::pair{cardPick, script::Screen::CardPick},
									 std::pair{contestRecord, script::Screen::ContestRecord},
									 std::pair{unnamed634, script::Screen::Unnamed634},
									 std::pair{geonet, script::Screen::Geonet},
									 std::pair{phraseInterview, script::Screen::PhraseInterview},
									 std::pair{autograph, script::Screen::Autograph}}) {
		Builder sb(1);
		sb.entry(0);
		sb.op(op).op(cmd::end);
		const Blob screenFile = sb.done();
		script::ScriptState ss;
		PT_CHECK(script::start(ss, one(screenFile), {0, 0, 0}) && script::step(ss, commands, one(screenFile), {}));
		PT_CHECK(ss.screen == screen && script::load(script::save(ss)) == ss);
		PT_CHECK(script::step(ss, commands, one(screenFile), {}) && !ss.contexts.empty());
		ss.screen.reset();
		PT_CHECK(script::step(ss, commands, one(screenFile), {}) && ss.contexts.empty());
	}
	// 388 0 asks for the pose at a berry tree and holds the script 185 frames; 388 1 asks for the usual form and yields
	// a frame; 388 2 is refused (tools/harness/script_tree_pose.py).
	{
		Builder pb(1);
		pb.entry(0);
		pb.op(treePose).u16(0).op(cmd::end);
		const Blob pf = pb.done();
		script::ScriptState ps;
		PT_CHECK(script::start(ps, one(pf), {0, 0, 0}) && script::step(ps, commands, one(pf), {}));
		PT_CHECK(ps.treePose == script::kTreePoseCrouch && script::load(script::save(ps)) == ps);
		int frames = 1;
		while (!ps.contexts.empty() && frames < 400 && script::step(ps, commands, one(pf), {})) {
			++frames;
		}
		PT_CHECK(ps.contexts.empty() && frames == 1 + script::kTreePoseFrames);
		Builder ub(1);
		ub.entry(0);
		ub.op(treePose).u16(1).op(cmd::end);
		const Blob uf = ub.done();
		script::ScriptState us;
		PT_CHECK(script::start(us, one(uf), {0, 0, 0}) && script::step(us, commands, one(uf), {}) && !us.contexts.empty());
		PT_CHECK(us.treePose == script::kTreePoseUsual && script::step(us, commands, one(uf), {}) && us.contexts.empty());
		Builder bad(1);
		bad.entry(0);
		bad.op(treePose).u16(2).op(cmd::end);
		script::ScriptState none;
		PT_CHECK(!runAll(none, bad.done()));
	}
	// 651 writes 1 when event variable 0x4043 + N holds its target, else 0; N 4 is refused
	// (tools/harness/script_variable_target.py). 614 clears flag 0x97C (tools/harness/script_clear_flag_97c.py).
	{
		Builder tb(1);
		tb.entry(0);
		tb.op(setNumber).u16(0x4046).u16(4355).op(atTarget).u8(3).u16(0x4080);
		tb.op(atTarget).u8(0).u16(0x4081).op(clearFlag614).op(cmd::end);
		const Blob tf = tb.done();
		script::ScriptState ts;
		PT_CHECK(script::setFlag(ts, 0x97C, true) && script::setFlag(ts, 0x97D, true));
		PT_CHECK(script::start(ts, one(tf), {0, 0, 0}) && script::step(ts, commands, one(tf), {}) && ts.contexts.empty());
		PT_CHECK(script::variable(ts, 0x4080).value_or(9) == 1 && script::variable(ts, 0x4081).value_or(9) == 0);
		PT_CHECK(!script::flag(ts, 0x97C).value_or(true) && script::flag(ts, 0x97D).value_or(false));
		Builder bad(1);
		bad.entry(0);
		bad.op(atTarget).u8(4).u16(0x4080).op(cmd::end);
		script::ScriptState none;
		PT_CHECK(!runAll(none, bad.done()));
	}
	// 43 shows its message whole at once and goes on in the same frame (tools/harness/script_message_at_once.py).
	{
		Builder ab(1);
		ab.entry(0);
		ab.op(showMessageAtOnce).u8(9).op(showMessageAtOnce).u8(5).op(cmd::end);
		const Blob af = ab.done();
		script::ScriptState as;
		PT_CHECK(script::start(as, one(af), {0, 0, 0}) && script::step(as, commands, one(af), {}) && as.contexts.empty());
		PT_CHECK(as.message && as.message->index == 5 && as.message->atOnce && !as.message->otherGlyphs && as.windowOpen);
		as.message->otherGlyphs = true;
		PT_CHECK(script::load(script::save(as)) == as);
	}
	// 387 asks whoever keeps the save to plant a berry (an item, a value) in the script's tree, in the same frame; an
	// item that is no berry is refused (tools/harness/script_plant_berry.py).
	{
		Builder pb(1);
		pb.entry(0);
		pb.op(setNumber).u16(0x8000).u16(150).op(plantBerry).u16(0x8000).op(plantBerry).u16(149).op(cmd::end);
		const Blob pf = pb.done();
		script::ScriptState ps;
		PT_CHECK(script::start(ps, one(pf), {0, 0, 0}) && script::step(ps, commands, one(pf), {}) && ps.contexts.empty());
		PT_CHECK((ps.berriesPlanted == std::vector<std::uint8_t>{2, 1}) && script::load(script::save(ps)) == ps);
		for (const std::uint16_t item : {std::uint16_t{148}, std::uint16_t{213}}) {
			Builder bad(1);
			bad.entry(0);
			bad.op(plantBerry).u16(item).op(cmd::end);
			script::ScriptState none;
			PT_CHECK(!runAll(none, bad.done()));
		}
	}
	// 540 asks whoever keeps the save to start roaming Pokémon, in order, in the same frame; past 5 is refused
	// (tools/harness/script_roamer.py).
	{
		Builder rb(1);
		rb.entry(0);
		rb.op(startRoamer).u8(3).op(startRoamer).u8(4).op(startRoamer).u8(5).op(cmd::end);
		const Blob rf = rb.done();
		script::ScriptState rs;
		PT_CHECK(script::start(rs, one(rf), {0, 0, 0}) && script::step(rs, commands, one(rf), {}) && rs.contexts.empty());
		PT_CHECK((rs.roamersStarted == std::vector<std::uint8_t>{3, 4, 5}) && script::load(script::save(rs)) == rs);
		Builder bad(1);
		bad.entry(0);
		bad.op(startRoamer).u8(6).op(cmd::end);
		script::ScriptState none;
		PT_CHECK(!runAll(none, bad.done()));
	}
	// 791 writes the player's tile x, height in whole tiles (halved toward zero) and tile z, in the same frame; with no
	// field given it is refused (tools/harness/script_player_place.py).
	{
		Builder pp(1);
		pp.entry(0);
		pp.op(playerPlace).u16(0x8004).u16(0x8005).u16(0x8006).op(cmd::end);
		const Blob ppf = pp.done();
		const auto placed = [&](std::int32_t height) -> std::optional<std::array<std::uint16_t, 3>> {
			script::ScriptState ps;
			script::Input in;
			in.playerAt = std::array<std::uint16_t, 2>{300, 502};
			in.playerGridHeight = height;
			if (!script::start(ps, one(ppf), {0, 0, 0}) || !script::step(ps, commands, one(ppf), in) ||
				!ps.contexts.empty()) {
				return std::nullopt;
			}
			return std::array<std::uint16_t, 3>{*script::variable(ps, 0x8004), *script::variable(ps, 0x8005),
												*script::variable(ps, 0x8006)};
		};
		using Place = std::array<std::uint16_t, 3>;
		PT_CHECK((placed(7) == Place{300, 3, 502}) && (placed(8) == Place{300, 4, 502}));
		PT_CHECK((placed(-3) == Place{300, 0xFFFF, 502}) && (placed(0) == Place{300, 0, 502}));
		script::ScriptState none;
		PT_CHECK(!runAll(none, ppf));
	}
	// 693 asks the field to keep a zone and a tile (values) as its escape point, in the same frame
	// (tools/harness/script_escape_point.py).
	{
		Builder eb(1);
		eb.entry(0);
		eb.op(setNumber).u16(0x8004).u16(266).op(setEscapePoint).u16(0x8004).u16(762).u16(714).op(cmd::end);
		const Blob ef = eb.done();
		script::ScriptState es;
		PT_CHECK(script::start(es, one(ef), {0, 0, 0}) && script::step(es, commands, one(ef), {}) && es.contexts.empty());
		PT_CHECK((es.escapePoint == script::EscapePoint{266, 762, 714}) && script::load(script::save(es)) == es);
	}
	// 235 asks for the white-out and yields; whoever runs the field makes it in place of the script.
	{
		Builder wo(1);
		wo.entry(0);
		wo.op(whiteOut);
		wo.op(cmd::end);
		const Blob wof = wo.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(wof), {0, 0, 0}) && script::step(e, commands, one(wof), {}));
		PT_CHECK(e.whiteOut && e.contexts.size() == 1);
	}

	// 466 adds to an accessory's count up to 9 and ignores ids 61-99; 469 records each new backdrop's order
	// (game-scripts.md, Commands 466 and 469). Operands are values: 0x8004 holds 60.
	{
		Builder fc(1);
		fc.entry(0);
		fc.op(setNumber).u16(0x8004).u16(60);
		fc.op(giveAccessory).u16(4).u16(1);
		fc.op(giveAccessory).u16(4).u16(9);
		fc.op(giveAccessory).u16(70).u16(1);
		fc.op(giveAccessory).u16(0x8004).u16(3);
		fc.op(giveBackdrop).u16(0);
		fc.op(giveBackdrop).u16(5);
		fc.op(giveBackdrop).u16(0);
		fc.op(cmd::end);
		script::ScriptState e;
		PT_CHECK(runAll(e, fc.done()));
		std::array<std::uint8_t, script::kAccessoryIds> counts{};
		counts[4] = 9;
		counts[60] = 3;
		PT_CHECK(e.accessories == counts);
		PT_CHECK(e.backdrops[0] == 0 && e.backdrops[5] == 1 &&
				 std::ranges::count(e.backdrops, script::kBackdropNotOwned) == script::kBackdropCount - 2);
		PT_CHECK(script::load(script::save(e)) == e);
		for (const auto &[command, id] : {std::pair{giveAccessory, 100}, {giveBackdrop, 18}}) {
			Builder bad(1);
			bad.entry(0);
			bad.op(command).u16(static_cast<std::uint16_t>(id));
			if (command == giveAccessory) {
				bad.u16(1);
			}
			bad.op(cmd::end);
			script::ScriptState refused;
			PT_CHECK(!runAll(refused, bad.done()));
		}
	}

	// 51 opens the window and goes on; 52 closes it.
	Builder wn(1);
	wn.entry(0);
	wn.op(openWindow);
	wn.op(setNumber).u16(0x8004).u16(1);
	wn.op(cmd::end);
	script::ScriptState opened;
	PT_CHECK(runAll(opened, wn.done()) && opened.windowOpen && script::variable(opened, 0x8004) == 1);

	// 230 shows the trainer's line of that kind from the trainers' bank and waits until it is out; no such line, or no
	// trainer messages given, stops it.
	Builder tl(1);
	tl.entry(0);
	tl.op(setNumber).u16(0x8005).u16(2);
	tl.op(trainerLine).u16(14).u16(0x8005);
	tl.op(closeMessage);
	tl.op(cmd::end);
	const Blob tlf = tl.done();
	script::Input lines;
	lines.trainerText = [](std::uint16_t trainer, std::uint16_t kind) -> std::optional<std::uint16_t> {
		if (trainer == 14 && kind == 2)
			return 62;
		return std::nullopt;
	};
	script::ScriptState said;
	PT_CHECK(script::start(said, one(tlf), {0, 0, 0}) && script::step(said, commands, one(tlf), lines));
	PT_CHECK((said.message == script::Message{script::kTrainerBank, 62}) && said.windowOpen && said.contexts.size() == 1);
	lines.messageOut = true;
	PT_CHECK(script::step(said, commands, one(tlf), lines) && said.contexts.empty() && !said.message && !said.windowOpen);
	script::ScriptState noLine;
	lines.trainerText = [](std::uint16_t, std::uint16_t) { return std::optional<std::uint16_t>{}; };
	PT_CHECK(script::start(noLine, one(tlf), {0, 0, 0}) && !script::step(noLine, commands, one(tlf), lines));
	script::ScriptState noText;
	PT_CHECK(script::start(noText, one(tlf), {0, 0, 0}) && !script::step(noText, commands, one(tlf)));

	// 231 and 232 give the message kinds for the event's trainer: single, first of a double pair, second.
	for (const auto &[command, number, want] :
		 {std::tuple{trainerKinds, std::uint16_t{3013}, std::array<int, 3>{0, 2, 0}}, {trainerKinds, 3014, {3, 5, 6}},
		  {trainerKinds, 5014, {7, 9, 10}}, {otherTrainerKinds, 3013, {0x11, 0, 0}}, {otherTrainerKinds, 3014, {0x12, 0, 6}},
		  {otherTrainerKinds, 5014, {0x13, 0, 10}}}) {
		Builder kb(1);
		kb.entry(0);
		kb.op(command).u16(0x8004).u16(0x8005).u16(0x8006);
		kb.op(cmd::end);
		const Blob kf = kb.done();
		script::ScriptState e;
		e.number = number;
		PT_CHECK(script::start(e, one(kf), {0, 0, 0}) && script::step(e, commands, one(kf), withTrainers));
		PT_CHECK(script::variable(e, 0x8004) == want[0] && script::variable(e, 0x8005) == want[1] &&
				 script::variable(e, 0x8006) == want[2]);
	}

	// 54 builds a board and shows its message, waiting until it is out; 56 3 posts an open, which 57 waits for: it is
	// served 6 steps after it is posted, and the script goes on 4 steps after that; 56 4 removes the board, and 57 then
	// does not wait.
	Builder bd(1);
	bd.entry(0);
	bd.op(showBoard).u8(3).u8(1).u16(0).u16(0x800C);
	bd.op(boardRequest).u8(3);
	bd.op(waitBoard);
	bd.op(setNumber).u16(0x8004).u16(1);
	bd.op(boardRequest).u8(4);
	bd.op(waitBoard);
	bd.op(setNumber).u16(0x8005).u16(1);
	bd.op(cmd::end);
	const Blob bdf = bd.done();
	script::ScriptState sb;
	script::Input out;
	out.messageOut = true;
	PT_CHECK(script::start(sb, one(bdf), {0, 0, 0}) && script::step(sb, commands, one(bdf)));
	PT_CHECK((sb.board == script::Board{1, 0, 0, 0}) && (sb.message == script::Message{0, 3}));
	PT_CHECK(script::step(sb, commands, one(bdf), out) && sb.board && sb.board->request == 3);
	int steps = 0;
	while (steps < 20 && !sb.contexts.empty()) {
		PT_CHECK(script::step(sb, commands, one(bdf), out));
		++steps;
	}
	PT_CHECK(steps == script::kBoardFrames + script::kAfterServe && sb.contexts.empty() && !sb.board && !sb.message);
	PT_CHECK(script::variable(sb, 0x8004) == 1 && script::variable(sb, 0x8005) == 1);
	for (const auto &bad : {std::pair{std::uint8_t{3}, std::uint8_t{5}}, {std::uint8_t{4}, std::uint8_t{3}}}) {
		Builder bb(1);
		bb.entry(0);
		bb.op(showBoard).u8(0).u8(bad.first).u16(0).u16(0x800C);
		bb.op(boardRequest).u8(bad.second);
		bb.op(cmd::end);
		script::ScriptState e;
		PT_CHECK(!runAll(e, bb.done()));
	}
	// 55 builds a board with no message, its build request served at the next step, where 57 lets the script on
	// (tools/harness/script_board55.py); a style past 3 stops.
	{
		Builder b5(1);
		b5.entry(0);
		b5.op(buildBoard).u8(2).u16(0x8004).op(waitBoard).op(setNumber).u16(0x8005).u16(1).op(cmd::end);
		const Blob b5f = b5.done();
		script::ScriptState s5;
		PT_CHECK(script::start(s5, one(b5f), {0, 0, 0}) && script::step(s5, commands, one(b5f)));
		PT_CHECK((s5.board == script::Board{2, 0x8004, 1, 0}) && !s5.message && s5.contexts.size() == 1);
		PT_CHECK(script::load(script::save(s5)) == s5);
		PT_CHECK(script::step(s5, commands, one(b5f)) && s5.contexts.empty() && s5.board && s5.board->request == 0);
		PT_CHECK(script::variable(s5, 0x8005) == 1);
		Builder b3(1);
		b3.entry(0);
		b3.op(buildBoard).u8(4).u16(0).op(cmd::end);
		script::ScriptState e;
		PT_CHECK(!runAll(e, b3.done()));
	}
	Builder nb(1);
	nb.entry(0);
	nb.op(boardRequest).u8(3);
	nb.op(cmd::end);
	script::ScriptState noBoard;
	PT_CHECK(!runAll(noBoard, nb.done()));

	// 59 waits for the player to leave the sign: A or B give 0, a direction 0 and turns the player (up before down,
	// left, right), X 1. 58 shows a page on the board and gives 2 once it is out; A does not end it.
	const auto signWait = [&](bool page, std::vector<script::Input> frames) {
		Builder sw(1);
		sw.entry(0);
		sw.op(showBoard).u8(3).u8(0).u16(0).u16(0x800C);
		if (page) {
			sw.op(boardPage).u8(5).u16(0x8004);
		} else {
			sw.op(leaveSign).u16(0x8004);
		}
		sw.op(cmd::end);
		const Blob swf = sw.done();
		script::ScriptState e;
		script::Input shown;
		shown.messageOut = true;
		PT_CHECK(script::start(e, one(swf), {0, 0, 0}) && script::step(e, commands, one(swf)) &&
				 script::step(e, commands, one(swf), shown));
		for (const script::Input &in : frames) {
			PT_CHECK(script::step(e, commands, one(swf), in));
		}
		return e;
	};
	const auto keys = [](std::uint16_t k, bool textOut = false) {
		script::Input in;
		in.pressed = k;
		in.messageOut = textOut;
		return in;
	};
	const auto answer = [](const script::ScriptState &e) {
		return e.contexts.empty() ? static_cast<int>(*script::variable(e, 0x8004)) : -1;
	};
	using namespace script::pad;
	PT_CHECK(answer(signWait(false, {keys(0), keys(0)})) == -1);
	PT_CHECK(answer(signWait(false, {keys(0), keys(a)})) == 0 && answer(signWait(false, {keys(b)})) == 0);
	for (const auto &[k, facing] : {std::pair{up, 0}, {down, 1}, {left, 2}, {right, 3}, {up | down, 0},
									{left | right, 2}, {x | right, 3}}) {
		const auto e = signWait(false, {keys(static_cast<std::uint16_t>(k))});
		PT_CHECK(answer(e) == 0 && e.turnPlayer == facing);
	}
	const auto byX = signWait(false, {keys(x)});
	PT_CHECK(answer(byX) == 1 && !byX.turnPlayer && byX.board);
	const auto paged = signWait(true, {});
	PT_CHECK(answer(paged) == -1 && (paged.message == script::Message{0, 5}));
	PT_CHECK(answer(signWait(true, {keys(a), keys(0, true)})) == 2);
	PT_CHECK(answer(signWait(true, {keys(a), keys(left)})) == 0 && signWait(true, {keys(left)}).turnPlayer == 2);
	PT_CHECK(answer(signWait(true, {keys(x)})) == 1);
	Builder np(1);
	np.entry(0);
	np.op(boardPage).u8(5).u16(0x8004);
	np.op(cmd::end);
	script::ScriptState noPage;
	PT_CHECK(!runAll(noPage, np.done()));
	Builder nv(1);
	nv.entry(0);
	nv.op(leaveSign).u16(0x1234);
	nv.op(cmd::end);
	script::ScriptState noVariable;
	PT_CHECK(!runAll(noVariable, nv.done()));

	// 62 shows the YES/NO menu and waits: A gives the entry under the cursor (0 YES, 1 NO), B gives 1; up and down
	// move the cursor and stop at the ends; the script goes on a step after the answer.
	const auto ask = [&](std::vector<std::uint16_t> frames) {
		Builder yn(1);
		yn.entry(0);
		yn.op(yesNo).u16(0x8004);
		yn.op(cmd::end);
		const Blob ynf = yn.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(ynf), {0, 0, 0}) && script::step(e, commands, one(ynf)));
		PT_CHECK(e.choice == 0);
		for (const std::uint16_t k : frames) {
			PT_CHECK(script::step(e, commands, one(ynf), keys(k)));
		}
		return e;
	};
	PT_CHECK(answer(ask({0, x, left, right, 0})) == -1);
	PT_CHECK(answer(ask({a, 0})) == 0 && answer(ask({b, 0})) == 1 && answer(ask({down, a, 0})) == 1);
	PT_CHECK(answer(ask({down, down, a, 0})) == 1 && answer(ask({down, up, a, 0})) == 0 && answer(ask({up, a, 0})) == 0);
	const auto oneStep = ask({a});
	PT_CHECK(!oneStep.choice && !oneStep.contexts.empty() && script::variable(oneStep, 0x8004) == 0);
	const auto onNo = ask({down});
	PT_CHECK(onNo.choice == 1 && !onNo.contexts.empty());
	Builder nq(1);
	nq.entry(0);
	nq.op(yesNo).u16(0x1234);
	nq.op(cmd::end);
	script::ScriptState noAnswer;
	PT_CHECK(!runAll(noAnswer, nq.done()));

	// 188 starts a fade and goes on; 189 waits until 2 × steps × step frames + 3 frames after the 188. A colour of
	// 0x7FFF is white, 0xFFFF keeps the last fade's colour, any other is black.
	const auto faded = [&](std::uint16_t count, std::uint16_t frames, std::uint16_t kind, std::uint16_t colour,
						   std::optional<script::Fade> before) {
		Builder fb(1);
		fb.entry(0);
		fb.op(startFade).u16(count).u16(frames).u16(kind).u16(colour);
		fb.op(waitFade);
		fb.op(cmd::end);
		const Blob fbf = fb.done();
		script::ScriptState e;
		e.fade = before;
		PT_CHECK(script::start(e, one(fbf), {0, 0, 0}));
		int took = 0;
		for (; took < 100 && !e.contexts.empty(); ++took) {
			PT_CHECK(script::step(e, commands, one(fbf)));
		}
		return std::pair{took - 1, e.fade};
	};
	const script::Fade whiteIn{true, true, 1, 1, 0};
	PT_CHECK(faded(1, 1, 0, 0, {}) == (std::pair{5, std::optional{script::Fade{false, false, 1, 1, 5}}}));
	PT_CHECK(faded(2, 3, 1, 0x7FFF, {}) == (std::pair{15, std::optional{script::Fade{true, true, 2, 3, 15}}}));
	PT_CHECK(faded(1, 1, 0, 0xFFFF, whiteIn).second->white && !faded(1, 1, 0, 0xFFFF, {}).second->white);
	PT_CHECK(!faded(1, 1, 0, 0x001F, whiteIn).second->white);
	for (const auto &bad : {std::array<std::uint16_t, 3>{0, 1, 0}, {1, 0, 0}, {1, 1, 2}}) {
		Builder bf(1);
		bf.entry(0);
		bf.op(startFade).u16(bad[0]).u16(bad[1]).u16(bad[2]).u16(0);
		bf.op(cmd::end);
		script::ScriptState e;
		PT_CHECK(!runAll(e, bf.done()));
	}
	Builder fadeless(1);
	fadeless.entry(0);
	fadeless.op(waitFade);
	fadeless.op(cmd::end);
	const Blob fadelessFile = fadeless.done();
	script::ScriptState noFade;
	PT_CHECK(script::start(noFade, one(fadelessFile), {0, 0, 0}));
	int fadelessSteps = 0;
	for (; fadelessSteps < 10 && !noFade.contexts.empty(); ++fadelessSteps) {
		PT_CHECK(script::step(noFade, commands, one(fadelessFile)));
	}
	PT_CHECK(fadelessSteps - 1 == static_cast<int>(script::kFadeTail));

	// 3 sets its variable to the count and lowers it every other step; the script goes on 2 × count + 1 steps after
	// the 3. A count of 0 wraps.
	const auto counts = [&](std::uint16_t count, std::optional<std::pair<int, std::uint16_t>> cut) {
		Builder cd(1);
		cd.entry(0);
		cd.op(countDown).u16(count).u16(0x8004);
		cd.op(cmd::end);
		const Blob cdf = cd.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(cdf), {0, 0, 0}) && script::step(e, commands, one(cdf)));
		PT_CHECK(script::variable(e, 0x8004) == count);
		std::vector<std::uint16_t> seen;
		int took = 0;
		for (; took < 200 && !e.contexts.empty(); ++took) {
			if (cut && took + 1 == cut->first) {
				PT_CHECK(script::setVariable(e, 0x8004, cut->second));
			}
			PT_CHECK(script::step(e, commands, one(cdf)));
			seen.push_back(*script::variable(e, 0x8004));
		}
		return std::pair{took, seen};
	};
	PT_CHECK(counts(1, {}) == (std::pair{3, std::vector<std::uint16_t>{0, 0, 0}}));
	PT_CHECK(counts(2, {}) == (std::pair{5, std::vector<std::uint16_t>{1, 1, 0, 0, 0}}));
	PT_CHECK(counts(30, {}).first == 61 && counts(30, std::pair{5, std::uint16_t{1}}).first == 7);
	PT_CHECK(counts(0, {}).first == 200 && counts(0, {}).second.front() == 0xFFFF);

	// A Pokémon Center's commands: 203 gathers changes to the player's look and goes on two steps later, 204 hands
	// them over; 513, 410 and 347 write the zone, the party's count of non-eggs and a badge; 571 asks for the
	// healing machine and waits 180 + 34 × balls steps; 334 asks for the heal.
	Builder pc(1);
	pc.entry(0);
	pc.op(changePlayer).u16(0x100);
	pc.op(applyPlayer);
	pc.op(zoneNumber).u16(0x8004);
	pc.op(hatchedCount).u16(0x8005);
	pc.op(hasBadge).u16(0x8007).u16(0x8006);
	pc.op(healMachine).u16(0x8005);
	pc.op(healParty);
	pc.op(cmd::end);
	const Blob pcf = pc.done();
	script::ScriptState center;
	PT_CHECK(script::setVariable(center, 0x8007, 2));
	script::Input atCenter;
	atCenter.zone = 420;
	atCenter.hatched = 2;
	atCenter.badges = 0x05;
	PT_CHECK(script::start(center, one(pcf), {0, 0, 0}) && script::step(center, commands, one(pcf), atCenter));
	PT_CHECK(center.playerChanges == 0x100 && !center.playerChange);
	PT_CHECK(script::step(center, commands, one(pcf), atCenter) && center.playerChanges == 0x100);
	PT_CHECK(script::step(center, commands, one(pcf), atCenter) && center.playerChange == 0x100 && center.playerChanges == 0);
	PT_CHECK(script::variable(center, 0x8004) == 420 && script::variable(center, 0x8005) == 2 &&
			 script::variable(center, 0x8006) == 1 && center.healMachine == 2 && !center.heal);
	int machine = 0;
	for (; machine < 400 && !center.heal; ++machine) {
		PT_CHECK(script::step(center, commands, one(pcf), atCenter));
	}
	PT_CHECK(machine == 180 + 34 * 2 && center.contexts.empty());
	for (const auto &[badge, gives] : {std::pair{0, 1}, {1, 0}, {2, 1}}) {
		Builder bg(1);
		bg.entry(0);
		bg.op(hasBadge).u16(static_cast<std::uint16_t>(badge)).u16(0x8004);
		bg.op(cmd::end);
		const Blob bgf = bg.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(bgf), {0, 0, 0}) && script::step(e, commands, one(bgf), atCenter));
		PT_CHECK(script::variable(e, 0x8004) == gives);
	}
	for (const auto &missing : {std::pair{hasBadge, 2}, {hatchedCount, 1}, {zoneNumber, 1}}) {
		Builder nb2(1);
		nb2.entry(0);
		nb2.op(missing.first);
		if (missing.second == 2) {
			nb2.u16(0);
		}
		nb2.u16(0x8004);
		nb2.op(cmd::end);
		script::ScriptState e;
		PT_CHECK(!runAll(e, nb2.done()));
	}
	Builder b8(1);
	b8.entry(0);
	b8.op(hasBadge).u16(8).u16(0x8004);
	b8.op(cmd::end);
	const Blob b8f = b8.done();
	script::ScriptState noBadge8;
	PT_CHECK(script::start(noBadge8, one(b8f), {0, 0, 0}) && !script::step(noBadge8, commands, one(b8f), atCenter));
	// 608 and 778 add an event's points (a plain number) to the score, up to 99,999,999; an event past the table (0x8004 is
	// not read as a variable), or no table, is refused.
	{
		const std::array<std::uint16_t, 3> pointsTable{1, 2, 30};
		script::Input in;
		in.scorePoints = pointsTable;
		Builder scoreScript(1);
		scoreScript.entry(0);
		scoreScript.op(addScore).u16(2);
		scoreScript.op(addScore).u16(0);
		scoreScript.op(addScoreToo).u16(2);
		scoreScript.op(cmd::end);
		const Blob scoreFile = scoreScript.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(scoreFile), {0, 0, 0}) && script::step(e, commands, one(scoreFile), in));
		PT_CHECK(e.score == 61 && e.contexts.empty());
		script::ScriptState nearCap;
		nearCap.score = script::kScoreMax - 10;
		PT_CHECK(script::start(nearCap, one(scoreFile), {0, 0, 0}) && script::step(nearCap, commands, one(scoreFile), in) &&
				 nearCap.score == script::kScoreMax);
		PT_CHECK(script::load(script::save(nearCap)) == nearCap);
		Builder pastEnd(1);
		pastEnd.entry(0);
		pastEnd.op(addScore).u16(0x8004);  // a plain number, never a variable
		pastEnd.op(cmd::end);
		const Blob pastf = pastEnd.done();
		script::ScriptState pastTable, noTable;
		PT_CHECK(script::start(pastTable, one(pastf), {0, 0, 0}) && !script::step(pastTable, commands, one(pastf), in));
		PT_CHECK(script::start(noTable, one(scoreFile), {0, 0, 0}) && !script::step(noTable, commands, one(scoreFile), {}));
	}
	// 595 0 starts a timed run and sets flag 0x979; 595 1 clears the flag, gives the bonus for the whole seconds the run
	// took (frames x 560,190 / 33,513,982) and adds event 17 to the score; another value, or no points table, is refused
	// (tools/harness/script_timed_run.py).
	{
		std::array<std::uint16_t, 18> pointsTable{};
		pointsTable[script::kTimedRunEvent] = 10;
		script::Input in;
		in.scorePoints = pointsTable;
		const auto run = [&](std::uint16_t first, int frames, const script::Input &with) {
			Builder tb(1);
			tb.entry(0);
			tb.op(timedRun).u16(first).op(cmd::end);
			const Blob tf = tb.done();
			Builder eb(1);
			eb.entry(0);
			eb.op(timedRun).u16(1).op(cmd::end);
			const Blob ef = eb.done();
			script::ScriptState ts;
			if (!script::start(ts, one(tf), {0, 0, 0}) || !script::step(ts, commands, one(tf), with)) {
				return std::optional<std::tuple<bool, std::uint16_t, std::uint32_t, bool>>{};
			}
			const bool flagged = script::flag(ts, script::kTimedRunFlag).value_or(false);
			for (int frame = 0; frame < frames; ++frame) {
				PT_CHECK(script::step(ts, commands, one(tf), with));
			}
			PT_CHECK(script::load(script::save(ts)) == ts);
			if (!script::start(ts, one(ef), {0, 0, 0}) || !script::step(ts, commands, one(ef), with)) {
				return std::optional<std::tuple<bool, std::uint16_t, std::uint32_t, bool>>{};
			}
			return std::optional{std::tuple{flagged, ts.timeBonus, ts.score, script::flag(ts, script::kTimedRunFlag).value_or(true)}};
		};
		// 122 frames between them is 2.04 seconds, and 1202 is 20.09.
		PT_CHECK((run(0, 121, in) == std::tuple{true, std::uint16_t{1996}, std::uint32_t{10}, false}));
		PT_CHECK((run(0, 1201, in) == std::tuple{true, std::uint16_t{1960}, std::uint32_t{10}, false}));
		PT_CHECK((run(1, 0, in) == std::tuple{false, std::uint16_t{0}, std::uint32_t{20}, false}));
		PT_CHECK(!run(2, 0, in) && !run(0, 0, {}));
	}
	// 624 writes V's mark (or 0) into variable 0x4036 + V in the same frame; V past 3 is refused
	// (tools/harness/script_event_marks.py).
	{
		const auto marked = [&](std::uint16_t v, std::uint8_t on) {
			Builder mb(1);
			mb.entry(0);
			for (std::uint16_t k = 0; k < 4; ++k) {
				mb.op(setNumber).u16(static_cast<std::uint16_t>(0x4036 + k)).u16(0xFFFF);
			}
			mb.op(setNumber).u16(0x8004).u16(2).op(setEventMark).u16(v).u8(on).op(cmd::end);
			const Blob mf = mb.done();
			script::ScriptState ms;
			const bool ran = script::start(ms, one(mf), {0, 0, 0}) && script::step(ms, commands, one(mf), {});
			std::array<std::uint16_t, 4> got{};
			for (std::uint16_t k = 0; k < 4; ++k) {
				got[k] = script::variable(ms, static_cast<std::uint16_t>(0x4036 + k)).value_or(0xFFFF);
			}
			return std::optional{std::pair{ran && ms.contexts.empty(), got}};
		};
		using Marks = std::array<std::uint16_t, 4>;
		constexpr std::uint16_t u = 0xFFFF;
		PT_CHECK((marked(0, 1)->second == Marks{520, u, u, u}) && (marked(3, 1)->second == Marks{u, u, u, 4136}));
		PT_CHECK((marked(0x8004, 1)->second == Marks{u, u, 786, u}) && (marked(1, 0)->second == Marks{u, 0, u, u}));
		PT_CHECK(marked(2, 1)->first && !marked(4, 1)->first);
	}
	// 485 counts a game record (a plain number) one more, up to its cap; a record past the 0x94, or no caps, is refused.
	{
		std::vector<std::uint32_t> recordCaps(script::kRecordCount, script::kWideCap);
		recordCaps[0x73] = script::kNarrowCap;
		script::Input in;
		in.recordCaps = recordCaps;
		Builder countScript(1);
		countScript.entry(0);
		countScript.op(countRecord).u16(0x31).op(countRecord).u16(0x31).op(countRecord).u16(0x73);
		countScript.op(cmd::end);
		const Blob countFile = countScript.done();
		script::ScriptState e;
		e.records[0x73] = script::kNarrowCap - 1;
		PT_CHECK(script::start(e, one(countFile), {0, 0, 0}) && script::step(e, commands, one(countFile), in));
		PT_CHECK(e.records[0x31] == 2 && e.records[0x73] == script::kNarrowCap && e.contexts.empty());
		PT_CHECK(script::load(script::save(e)) == e);
		script::ScriptState over;
		over.records[0x31] = 0xFFFF'FFFEu;  // past its cap: set to the cap, as the game does
		PT_CHECK(script::start(over, one(countFile), {0, 0, 0}) && script::step(over, commands, one(countFile), in));
		PT_CHECK(over.records[0x31] == script::kWideCap);
		script::ScriptState wide;
		wide.records[0x73] = 0x10000;
		PT_CHECK(!script::load(script::save(wide)));
		Builder pastEnd(1);
		pastEnd.entry(0);
		pastEnd.op(countRecord).u16(0x94);
		pastEnd.op(cmd::end);
		const Blob pastf = pastEnd.done();
		script::ScriptState pastRecords, noCaps;
		PT_CHECK(script::start(pastRecords, one(pastf), {0, 0, 0}) && !script::step(pastRecords, commands, one(pastf), in));
		PT_CHECK(script::start(noCaps, one(countFile), {0, 0, 0}) && !script::step(noCaps, commands, one(countFile), {}));
	}
	// 757 puts a 4-byte number in a buffer with its count of digits and padding by its style; more digits than the
	// count, or a style past 3, is refused (tools/harness/script_number.py).
	{
		const auto put = [&](std::uint8_t slot, std::uint32_t v, std::uint8_t style, std::uint8_t count) {
			Builder pb(1);
			pb.entry(0);
			pb.op(bufferPaddedNumber).u8(slot).u16(static_cast<std::uint16_t>(v)).u16(static_cast<std::uint16_t>(v >> 16));
			pb.u8(style).u8(count).op(cmd::end);
			const Blob pf = pb.done();
			script::ScriptState ps;
			const bool ran = script::start(ps, one(pf), {0, 0, 0}) && script::step(ps, commands, one(pf), {});
			PT_CHECK(script::load(script::save(ps)) == ps);
			return ran && ps.buffers[slot] == script::Text::PaddedNumber ? std::optional{ps.bufferNumbers[slot]} : std::nullopt;
		};
		using script::BufferNumber, script::NumberPad;
		PT_CHECK((put(0, 1234, 1, 6) == BufferNumber{1234, 6, NumberPad::Spaces}));
		PT_CHECK((put(0, 1234, 2, 6) == BufferNumber{1234, 6, NumberPad::Zeros}));
		PT_CHECK((put(0, 1234, 0, 6) == BufferNumber{1234, 4, NumberPad::None}));
		PT_CHECK((put(1, 120000, 1, 6) == BufferNumber{120000, 6, NumberPad::Spaces}));
		PT_CHECK((put(0, 0, 0, 3) == BufferNumber{0, 1, NumberPad::None}));
		PT_CHECK((put(0, 7, 3, 4) == BufferNumber{7, 4, NumberPad::None}));
		PT_CHECK(!put(2, 1234567, 1, 3) && !put(0, 7, 4, 4));
	}
	// 821 adds a 4-byte amount to a game record, the sum taken in 32 bits, up to its cap
	// (tools/harness/script_records.py).
	{
		std::vector<std::uint32_t> recordCaps(script::kRecordCount, script::kWideCap);
		recordCaps[0x73] = script::kNarrowCap;
		recordCaps[0x23] = script::kWideLargerCap;
		script::Input in;
		in.recordCaps = recordCaps;
		const auto added = [&](std::uint16_t id, std::uint32_t start, std::uint32_t amount) -> std::optional<std::uint32_t> {
			Builder ab(1);
			ab.entry(0);
			ab.op(addToRecord).u16(id).u16(static_cast<std::uint16_t>(amount)).u16(static_cast<std::uint16_t>(amount >> 16));
			ab.op(cmd::end);
			const Blob af = ab.done();
			script::ScriptState as;
			if (id < script::kRecordCount) {
				as.records[id] = start;
			}
			if (!script::start(as, one(af), {0, 0, 0}) || !script::step(as, commands, one(af), in) || !as.contexts.empty()) {
				return std::nullopt;
			}
			return as.records[id];
		};
		PT_CHECK(added(0x23, 5, 100'000) == 100'005u);
		PT_CHECK(added(0x23, 999'999'000, 999'999) == script::kWideLargerCap);
		PT_CHECK(added(0x31, 999'000, 1'000) == script::kWideCap);
		PT_CHECK(added(0x73, 9'950, 100) == script::kNarrowCap);
		PT_CHECK(added(0x23, 5, 0xFFFF'FFFFu) == 4u);
		PT_CHECK(!added(0x94, 0, 1));
	}
	// 696 writes a record of kind 10 of a party slot (a value) into group 2 as 566 writes its own: the date, the
	// species, gender, language, game and name; a second leaves it (tools/harness/script_member_record.py). A slot past the
	// party, or no date, is refused.
	{
		Builder rm(1);
		rm.entry(0);
		rm.op(recordMember).u16(0x8005).op(recordMember).u16(0x8005).op(cmd::end);
		const Blob rmf = rm.done();
		const script::MemberNote togepi{175, 0, 2, 12, {0x12B, 0x12C, 0x12D, 0xFFFF}};
		script::Input in;
		in.date = std::array<std::uint8_t, 4>{4, 1, 1, 26};
		in.memberNote = [&](std::uint16_t slot) { return slot == 0 ? std::optional{togepi} : std::nullopt; };
		script::ScriptState e;
		PT_CHECK(script::start(e, one(rmf), {0, 0, 0}) && script::step(e, commands, one(rmf), in) && e.contexts.empty());
		script::Record want{10, 0, {4, 1, 1, 26}, 175, 0};
		want.language = 2;
		want.version = 12;
		want.name = togepi.name;
		PT_CHECK(e.group2[0] == want && e.group2[1] == script::Record{});
		PT_CHECK(script::load(script::save(e)) == e);
		script::ScriptState beyond, undated;
		PT_CHECK(script::setVariable(beyond, 0x8005, 1));
		PT_CHECK(script::start(beyond, one(rmf), {0, 0, 0}) && !script::step(beyond, commands, one(rmf), in));
		in.date.reset();
		PT_CHECK(script::start(undated, one(rmf), {0, 0, 0}) && !script::step(undated, commands, one(rmf), in));
	}
	// The look chooser (game-scripts.md, Commands 217 and 340-342): 340 names the four offered looks' classes in
	// buffers 0-3; 341 and 668 give a row's class and look; 342 sets the look; 217 names the look's class; 836 names
	// a class; 838 empties a buffer. Rows past 3, a look that is not the gender's and no looks given are refused.
	{
		const std::array<script::Look, 3> genderLooks{{{3, 60}, {5, 6}, {11, 24}}};
		script::Input in;
		in.looks = genderLooks;
		in.offeredLooks = std::array<script::Look, script::kLookRows>{{{5, 6}, {11, 24}, {3, 60}, {5, 6}}};
		const auto runWith = [&](script::ScriptState &st, const Blob &b, const script::Input &input) {
			return script::start(st, one(b), {0, 0, 0}) && script::step(st, commands, one(b), input) && st.contexts.empty();
		};
		Builder lk(1);
		lk.entry(0);
		lk.op(bufferLooks);
		lk.op(setNumber).u16(0x8004).u16(2);
		lk.op(lookClass).u16(0x8004).u16(0x8005);
		lk.op(lookId).u16(1).u16(0x8006);
		lk.op(setLook).u16(0x8006);
		lk.op(bufferLook).u8(5);
		lk.op(bufferClass).u8(6).u16(0x8005);
		lk.op(clearBuffer).u8(1);
		lk.op(cmd::end);
		script::ScriptState e;
		e.look = 3;
		PT_CHECK(runWith(e, lk.done(), in));
		const auto names = script::Text::ClassWithArticle;
		PT_CHECK(e.buffers[0] == names && e.bufferValues[0] == 6 && e.buffers[2] == names && e.bufferValues[2] == 60);
		PT_CHECK(e.buffers[1] == script::Text::None && e.bufferValues[1] == 0);
		PT_CHECK(script::variable(e, 0x8005) == 60 && script::variable(e, 0x8006) == 11 && e.look == 11);
		PT_CHECK(e.buffers[5] == names && e.bufferValues[5] == 24 && e.buffers[6] == names && e.bufferValues[6] == 60);
		PT_CHECK(script::load(script::save(e)) == e);
		Builder row4(1);
		row4.entry(0);
		row4.op(lookId).u16(4).u16(0x8006);
		row4.op(cmd::end);
		script::ScriptState r4;
		PT_CHECK(!runWith(r4, row4.done(), in));
		Builder unknownLook(1);
		unknownLook.entry(0);
		unknownLook.op(bufferLook).u8(0);
		unknownLook.op(cmd::end);
		script::ScriptState stranger;
		stranger.look = 70;
		PT_CHECK(!runWith(stranger, unknownLook.done(), in));
		script::ScriptState noLooks;
		PT_CHECK(!runWith(noLooks, lk.done(), {}));
	}
	// 564 and 616 give the clock's weekday and hour; 395 asks the field to move a sign, as 394 a warp.
	{
		script::Input in;
		in.date = std::array<std::uint8_t, 4>{5, 2, 1, 26};
		in.hour = 20;
		Builder ck(1);
		ck.entry(0);
		ck.op(weekday).u16(0x8004);
		ck.op(hour).u16(0x8005);
		ck.op(setNumber).u16(0x8006).u16(243);
		ck.op(moveSign).u16(1).u16(0x8006).u16(650);
		ck.op(cmd::end);
		const Blob ckf = ck.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(ckf), {0, 0, 0}) && script::step(e, commands, one(ckf), in));
		PT_CHECK(script::variable(e, 0x8004) == 5 && script::variable(e, 0x8005) == 20);
		PT_CHECK((e.signMoves == std::vector<script::WarpMove>{{1, 243, 650}}));
		PT_CHECK(script::load(script::save(e)) == e);
		script::ScriptState noClock;
		PT_CHECK(script::start(noClock, one(ckf), {0, 0, 0}) && !script::step(noClock, commands, one(ckf), {}));
	}
	// 369 puts the lift down and goes on in the same step (tools/harness/script_hearthome_lift.py).
	{
		Builder lf(1);
		lf.entry(0);
		lf.op(resetLift).op(cmd::end);
		const Blob liftf = lf.done();
		script::ScriptState ls;
		ls.liftUp = true;
		PT_CHECK(script::load(script::save(ls)) == ls);
		PT_CHECK(script::start(ls, one(liftf), {0, 0, 0}) && script::step(ls, commands, one(liftf)));
		PT_CHECK(!ls.liftUp && ls.contexts.empty());
		// 367 sets the Pastoria Gym's water to level 1; 372 and 369 leave no water.
		Builder wf(1);
		wf.entry(0);
		wf.op(resetWater).op(cmd::end);
		const Blob waterf = wf.done();
		script::ScriptState ws;
		ws.liftUp = true;
		PT_CHECK(runAll(ws, waterf) && !ws.liftUp && ws.waterLevel == script::kStartingWaterLevel);
		PT_CHECK(script::load(script::save(ws)) == ws);
		Builder zf(1);
		zf.entry(0);
		zf.op(clearMapBlock).op(cmd::end);
		PT_CHECK(runAll(ws, zf.done()) && !ws.waterLevel);
		// 368 on a switch sets the level at once and holds the script while the water moves: 1 to 0 or 2 takes 96
		// frames, 0 to 0 34, 1 to 1 30, no switch 2; with no level or no field it fails
		// (tools/harness/script_water_switch.py).
		Builder pf(1);
		pf.entry(0);
		pf.op(pressWaterSwitch).op(cmd::end);
		const Blob pressf = pf.done();
		const auto pressed = [&](std::optional<std::uint8_t> from, std::optional<std::uint16_t> model) {
			script::ScriptState press;
			press.waterLevel = from;
			script::Input at;
			at.waterSwitch = model;
			int frames = 0;
			if (!script::start(press, one(pressf), {0, 0, 0})) {
				return std::pair{-1, press.waterLevel};
			}
			while (!press.contexts.empty() && frames < 400 && script::step(press, commands, one(pressf), at)) {
				++frames;
			}
			return std::pair{press.contexts.empty() ? frames : -1, press.waterLevel};
		};
		using Pressed = std::pair<int, std::optional<std::uint8_t>>;
		PT_CHECK(pressed(1, 0xF1) == Pressed(97, 0) && pressed(1, 0xEF) == Pressed(97, 2));
		PT_CHECK(pressed(0, 0xF1) == Pressed(35, 0) && pressed(1, 0xF0) == Pressed(31, 1));
		PT_CHECK(pressed(0, 0xEF) == Pressed(161, 2) && pressed(2, 0) == Pressed(3, 2));
		PT_CHECK(pressed(std::nullopt, 0xF1).first == -1 && pressed(1, std::nullopt).first == -1);
	}
	// 349 counts the badges, with those 348 gave; 288 puts the seen count; 199 gives 1 on the bike, else 0
	// (tools/harness/script_counts.py). With no save, 349 and 288 stop the script.
	{
		Builder cb(1);
		cb.entry(0);
		cb.op(giveBadge).u16(7).op(badgeCount).u16(0x8000).op(seenCount).u16(0x8001).op(onBicycle).u16(0x8002);
		cb.op(cmd::end);
		const Blob countf = cb.done();
		script::Input in;
		in.badges = 0x05;
		in.seen = 493;
		script::ScriptState cs;
		PT_CHECK(script::start(cs, one(countf), {0, 0, 0}) && script::step(cs, commands, one(countf), in));
		PT_CHECK(cs.contexts.empty() && *script::variable(cs, 0x8000) == 3 && *script::variable(cs, 0x8001) == 493);
		PT_CHECK(*script::variable(cs, 0x8002) == 0);
		in.onBicycle = true;
		script::ScriptState onBike;
		PT_CHECK(script::start(onBike, one(countf), {0, 0, 0}) && script::step(onBike, commands, one(countf), in));
		PT_CHECK(*script::variable(onBike, 0x8002) == 1);
		script::ScriptState bare;
		PT_CHECK(script::start(bare, one(countf), {0, 0, 0}) && !script::step(bare, commands, one(countf), {}));
	}
	// 659 copies event variable 0x4049, 646 0x4054, 647 0x4047 and 648 0x4048; 638 gives 1 when 0x4042 is 5 or more
	// (tools/harness/script_event_counts.py).
	{
		const auto ran = [&](std::uint16_t command, std::uint16_t from, std::uint16_t value) {
			Builder eb(1);
			eb.entry(0);
			eb.op(setNumber).u16(from).u16(value);
			eb.op(command).u16(0x8000);
			eb.op(cmd::end);
			script::ScriptState es;
			PT_CHECK(runAll(es, eb.done()));
			return *script::variable(es, 0x8000);
		};
		PT_CHECK(ran(undergroundCountA, 0x4049, 0) == 0 && ran(undergroundCountA, 0x4049, 300) == 300);
		PT_CHECK(ran(undergroundCountB, 0x4054, 3) == 3 && ran(undergroundCountB, 0x4049, 3) == 0);
		PT_CHECK(ran(undergroundCountC, 0x4047, 5) == 5 && ran(undergroundCountD, 0x4048, 6) == 6);
		PT_CHECK(ran(storeVisits, 0x4042, 4) == 0 && ran(storeVisits, 0x4042, 5) == 1 && ran(storeVisits, 0x4042, 9) == 1);
	}
	// 572 keeps its animation, asks for its two sounds and holds the script 316 frames, as in Hearthome City; an
	// animation other than 0 or 1 fails
	// (tools/harness/script_prop_animation.py).
	{
		const auto propFile = [](std::uint16_t animation, std::uint16_t set) {
			Builder pb(1);
			pb.entry(0);
			pb.op(propAnimation).u16(animation).u16(set);
			pb.op(cmd::end);
			return pb.done();
		};
		// Set 4 (Hearthome City and five other zones) and set 3 (the Battle Tower): the end sound and the end come a
		// round of 62 frames apart (tools/harness/field_prop_zones.py).
		struct PropRun {
			std::uint16_t set;
			int endSoundOn, endedOn;
		};
		for (const PropRun run : {PropRun{4, 250, 316}, PropRun{3, 188, 254}}) {
			const Blob propf = propFile(1, run.set);
			script::ScriptState ps;
			PT_CHECK(script::start(ps, one(propf), {0, 0, 0}) && script::step(ps, commands, one(propf), {}));
			// The animation is kept for the drawing until its frames are over.
			PT_CHECK(ps.propAnimation && ps.propAnimation->animation == 1 && ps.propAnimation->set == run.set);
			PT_CHECK(script::load(script::save(ps)) == ps);
			int frames = 1, startedOn = 0, endedOn = 0;
			ps.sounds.clear();
			while (!ps.contexts.empty() && frames < 400 && script::step(ps, commands, one(propf), {})) {
				++frames;
				for (const std::uint16_t sound : ps.sounds) {
					(sound == script::kPropStartSound ? startedOn : endedOn) = frames;
				}
				ps.sounds.clear();
			}
			PT_CHECK(ps.contexts.empty() && frames == 1 + run.endedOn && !ps.propAnimation);
			PT_CHECK(startedOn == 1 + script::kPropStartFrame && endedOn == 1 + run.endSoundOn);
		}
		for (const Blob &bad : {propFile(2, 4), propFile(0, 0)}) {
			script::ScriptState bs;
			PT_CHECK(script::start(bs, one(bad), {0, 0, 0}) && !script::step(bs, commands, one(bad), {}));
		}
	}
	// 671 holds the script 131 frames for shake 0 and 297 for shake 1; shake 2 fails (tools/harness/script_shake.py).
	{
		const auto shakeFile = [](std::uint16_t kind) {
			Builder kb(1);
			kb.entry(0);
			kb.op(shake).u16(kind);
			kb.op(cmd::end);
			return kb.done();
		};
		const auto framesOf = [&](std::uint16_t kind) {
			const Blob shaken = shakeFile(kind);
			script::ScriptState ss;
			int frames = 0;
			if (!script::start(ss, one(shaken), {0, 0, 0})) {
				return -1;
			}
			while (!ss.contexts.empty() && frames < 400 && script::step(ss, commands, one(shaken), {})) {
				++frames;
			}
			return ss.contexts.empty() ? frames : -1;
		};
		PT_CHECK(framesOf(0) == 132 && framesOf(1) == 298 && framesOf(2) == -1);
	}
	// 717 asks for weather effect 26 to be drawn and yields a frame (tools/harness/script_weather_set.py).
	{
		Builder wb(1);
		wb.entry(0);
		wb.op(drawWeather);
		wb.op(cmd::end);
		const Blob weatherf = wb.done();
		script::ScriptState ws;
		PT_CHECK(script::start(ws, one(weatherf), {0, 0, 0}) && script::step(ws, commands, one(weatherf), {}));
		PT_CHECK(ws.drawnWeather == 26 && !ws.contexts.empty());
		PT_CHECK(script::load(script::save(ws)) == ws);
		PT_CHECK(script::step(ws, commands, one(weatherf), {}) && ws.contexts.empty());
	}
	// 113: 1 when the money is at least the amount (four bytes, never a variable), else 0
	// (tools/harness/script_money.py). With no save it stops the script.
	{
		constexpr std::uint32_t kAmount = 0x10000;
		Builder mb(1);
		mb.entry(0);
		mb.op(hasMoney).u16(0x8000).u16(kAmount & 0xFFFF).u16(kAmount >> 16);
		mb.op(cmd::end);
		const Blob moneyf = mb.done();
		for (const auto &[money, want] : {std::pair{kAmount - 1, 0}, std::pair{kAmount, 1}, std::pair{kAmount + 1, 1}}) {
			script::Input in;
			in.money = money;
			script::ScriptState ms;
			PT_CHECK(script::start(ms, one(moneyf), {0, 0, 0}) && script::step(ms, commands, one(moneyf), in));
			PT_CHECK(ms.contexts.empty() && *script::variable(ms, 0x8000) == want);
		}
		script::ScriptState bare;
		PT_CHECK(script::start(bare, one(moneyf), {0, 0, 0}) && !script::step(bare, commands, one(moneyf), {}));
	}
	// 526 makes the map block the tram's at stop 2, or keeps the tram's own; 528 gives 5 at the stop written, else 6,
	// and fails with no tram; each in the same frame (tools/harness/script_tram.py).
	{
		const auto tram = [&](std::optional<std::uint8_t> before, std::uint16_t stop) {
			Builder tb(1);
			tb.entry(0);
			tb.op(setUpTram).op(tramAt).u16(stop).u16(0x800C).op(cmd::end);
			const Blob tf = tb.done();
			script::ScriptState ts;
			ts.waterLevel = 1;
			if (before) {
				ts.waterLevel.reset();
				ts.tramStop = before;
			}
			const bool ran = script::start(ts, one(tf), {0, 0, 0}) && script::step(ts, commands, one(tf), {});
			return std::tuple{ran && ts.contexts.empty(), ts.tramStop, ts.waterLevel, *script::variable(ts, 0x800C)};
		};
		PT_CHECK((tram(std::nullopt, 2) == std::tuple{true, std::optional<std::uint8_t>{2}, std::nullopt, 5}));
		PT_CHECK((tram(std::nullopt, 0) == std::tuple{true, std::optional<std::uint8_t>{2}, std::nullopt, 6}));
		PT_CHECK((tram(1, 1) == std::tuple{true, std::optional<std::uint8_t>{1}, std::nullopt, 5}));
		PT_CHECK((tram(0, 1) == std::tuple{true, std::optional<std::uint8_t>{0}, std::nullopt, 6}));
		Builder notram(1);
		notram.entry(0);
		notram.op(tramAt).u16(0).u16(0x800C).op(cmd::end);
		script::ScriptState none;
		PT_CHECK(!runAll(none, notram.done()));
	}
	// 527 moves the tram's stop at once by the stop it is at and the one asked for (a variable), asks the field for the
	// ride and waits until the field has made it; a mode past 3 and 4, or no tram, is refused
	// (tools/harness/script_tram_ride.py).
	{
		const auto ride = [&](std::optional<std::uint8_t> at, std::uint16_t asked, std::uint16_t mode) {
			Builder rb(1);
			rb.entry(0);
			rb.op(setNumber).u16(0x8006).u16(asked).op(rideTram).u16(0x8006).u16(mode).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
			const Blob rf = rb.done();
			script::ScriptState rs;
			rs.tramStop = at;
			if (!script::start(rs, one(rf), {0, 0, 0}) || !script::step(rs, commands, one(rf), {})) {
				return std::optional<std::pair<std::uint8_t, script::TramRide>>{};
			}
			PT_CHECK(rs.contexts.size() == 1 && script::load(script::save(rs)) == rs);
			PT_CHECK(script::step(rs, commands, one(rf), {}) && rs.contexts.size() == 1);
			const script::TramRide asking = *rs.tramRide;
			rs.tramRide.reset();
			PT_CHECK(script::step(rs, commands, one(rf), {}) && rs.contexts.empty() && script::variable(rs, 0x4000) == 1);
			return std::optional{std::pair{*rs.tramStop, asking}};
		};
		using script::TramRide;
		const std::array<std::array<std::uint8_t, 3>, 3> next{{{2, 1, 2}, {0, 2, 2}, {0, 1, 1}}};
		for (std::uint8_t at = 0; at < 3; ++at) {
			for (std::uint8_t asked = 0; asked < 3; ++asked) {
				const std::uint8_t to = next[at][asked];
				PT_CHECK((ride(at, asked, 3) == std::pair{to, TramRide{at, to, false}}));
			}
		}
		PT_CHECK((ride(2, 1, 4) == std::pair{std::uint8_t{1}, TramRide{2, 1, true}}));
		PT_CHECK((ride(0, 7, 3) == std::pair{std::uint8_t{2}, TramRide{0, 2, false}}));
		PT_CHECK(!ride(2, 0, 5) && !ride(std::nullopt, 0, 3));
	}
	// 573 asks the field for a trip to a zone, tile and facing and waits until it is made; kind 2 or 3 with its prop not
	// near the player goes on in the next frame with no trip; a kind or facing past 3, or no word on the props, is
	// refused (tools/harness/script_sail.py).
	{
		const auto trip = [&](std::uint8_t kind, std::uint8_t facing, std::optional<std::uint8_t> props) {
			Builder voyage(1);
			voyage.entry(0);
			voyage.op(sail).u8(kind).u8(facing).u16(288).u16(100).u16(502).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
			const Blob voyageFile = voyage.done();
			script::ScriptState ss;
			script::Input in;
			in.sailProps = props;
			if (!script::start(ss, one(voyageFile), {0, 0, 0}) || !script::step(ss, commands, one(voyageFile), in)) {
				return std::optional<std::pair<std::optional<script::Sail>, int>>{};
			}
			const std::optional<script::Sail> asked = ss.sail;
			PT_CHECK(script::load(script::save(ss)) == ss);
			int frames = 1;
			for (; !ss.contexts.empty() && frames < 4; ++frames) {
				PT_CHECK(script::step(ss, commands, one(voyageFile), in));
				ss.sail.reset();
			}
			PT_CHECK(ss.contexts.empty() && script::variable(ss, 0x4000) == 1);
			return std::optional{std::pair{asked, frames}};
		};
		using script::Sail;
		const auto made = [](std::uint8_t kind, std::uint8_t facing) {
			return std::optional{std::pair{std::optional{Sail{kind, facing, 288, 100, 502}}, 3}};
		};
		PT_CHECK(trip(0, 2, std::nullopt) == made(0, 2) && trip(1, 0, std::nullopt) == made(1, 0));
		PT_CHECK(trip(3, 3, std::uint8_t{1 << 3}) == made(3, 3) && trip(2, 1, std::uint8_t{1 << 2}) == made(2, 1));
		const auto skipped = std::optional{std::pair{std::optional<Sail>{}, 2}};
		PT_CHECK(trip(3, 3, std::uint8_t{1 << 2}) == skipped && trip(2, 0, std::uint8_t{0}) == skipped);
		PT_CHECK(!trip(4, 0, std::nullopt) && !trip(0, 4, std::nullopt) && !trip(3, 0, std::nullopt));
	}
	// 437 opens the records screen its value picks and waits until it is closed; past 5 is refused
	// (tools/harness/script_records_screen.py).
	{
		const auto shown = [&](std::uint16_t screen) {
			Builder rb(1);
			rb.entry(0);
			rb.op(setNumber).u16(0x8004).u16(2).op(showRecords).u16(screen).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
			const Blob rf = rb.done();
			script::ScriptState rs;
			if (!script::start(rs, one(rf), {0, 0, 0}) || !script::step(rs, commands, one(rf), {})) {
				return std::optional<std::uint8_t>{};
			}
			const std::optional<std::uint8_t> asked = rs.recordsScreen;
			PT_CHECK(script::load(script::save(rs)) == rs);
			PT_CHECK(script::step(rs, commands, one(rf), {}) && rs.contexts.size() == 1);
			rs.recordsScreen.reset();
			PT_CHECK(script::step(rs, commands, one(rf), {}) && rs.contexts.empty() && script::variable(rs, 0x4000) == 1);
			return asked;
		};
		PT_CHECK(shown(0) == 0 && shown(5) == 5 && shown(0x8004) == 2 && !shown(6));
	}
	// 712 opens the Battle Frontier record screen with its three values, the first two cut to a byte, and waits until it
	// is closed (tools/harness/script_frontier_record.py).
	{
		Builder fb(1);
		fb.entry(0);
		fb.op(setNumber).u16(0x8000).u16(0x105);
		fb.op(showFrontierRecord).u16(2).u16(0x8000).u16(9).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob ff = fb.done();
		script::ScriptState fs;
		PT_CHECK(script::start(fs, one(ff), {0, 0, 0}) && script::step(fs, commands, one(ff), {}));
		PT_CHECK((fs.frontierRecord == script::FrontierRecord{2, 5, 9}) && script::load(script::save(fs)) == fs);
		PT_CHECK(script::step(fs, commands, one(ff), {}) && fs.contexts.size() == 1);
		fs.frontierRecord.reset();
		PT_CHECK(script::step(fs, commands, one(ff), {}) && fs.contexts.empty() && script::variable(fs, 0x4000) == 1);
	}
	// 473 opens the Battle Tower record screen with its two values and waits until it is closed
	// (tools/harness/script_tower_record.py).
	{
		Builder tb(1);
		tb.entry(0);
		tb.op(setNumber).u16(0x8001).u16(1);
		tb.op(showTowerRecord).u16(0).u16(0x8001).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob tf = tb.done();
		script::ScriptState ts;
		PT_CHECK(script::start(ts, one(tf), {0, 0, 0}) && script::step(ts, commands, one(tf), {}));
		PT_CHECK((ts.towerRecord == script::TowerRecord{0, 1}) && script::load(script::save(ts)) == ts);
		PT_CHECK(script::step(ts, commands, one(tf), {}) && ts.contexts.size() == 1);
		ts.towerRecord.reset();
		PT_CHECK(script::step(ts, commands, one(tf), {}) && ts.contexts.empty() && script::variable(ts, 0x4000) == 1);
	}
	// 644 writes the count of Unown forms seen into its variable in the same frame; with no Pokédex given it is refused
	// (tools/harness/script_unown_seen.py).
	{
		Builder ub(1);
		ub.entry(0);
		ub.op(unownSeenCount).u16(0x8004).op(cmd::end);
		const Blob uf = ub.done();
		for (const std::uint8_t count : std::array<std::uint8_t, 3>{0, 3, 28}) {
			script::ScriptState us;
			script::Input in;
			in.unownSeen = count;
			PT_CHECK(script::start(us, one(uf), {0, 0, 0}) && script::step(us, commands, one(uf), in) &&
					 us.contexts.empty() && script::variable(us, 0x8004) == count);
		}
		script::ScriptState none;
		PT_CHECK(!runAll(none, uf));
	}
	// 805 gives 0 with the extra save data not made, else the count of species with a record in its chunk 0x20; with no
	// save given it is refused (tools/harness/script_hall_species.py).
	{
		Builder hb(1);
		hb.entry(0);
		hb.op(setNumber).u16(0x8005).u16(7).op(hallSpeciesCount).u16(0x8005).op(cmd::end);
		const Blob hf = hb.done();
		const auto counted = [&](std::optional<bool> made, std::optional<std::uint16_t> species) -> std::optional<int> {
			script::ScriptState hs;
			script::Input in;
			in.extraSaveMade = made;
			in.hallSpecies = species;
			if (!script::start(hs, one(hf), {0, 0, 0}) || !script::step(hs, commands, one(hf), in) ||
				!hs.contexts.empty()) {
				return std::nullopt;
			}
			return script::variable(hs, 0x8005).value_or(0xFFFF);
		};
		PT_CHECK(counted(false, std::nullopt) == 0 && counted(false, 30) == 0 && counted(true, 30) == 30);
		PT_CHECK(counted(true, 0) == 0 && !counted(true, std::nullopt) && !counted(std::nullopt, 30));
	}
	// 596 gives 1 when all 6 entries of save section 32 hold a Pokémon, else 0, in the same frame; with no save given it
	// is refused (tools/harness/script_transfer_full.py).
	{
		Builder tb(1);
		tb.entry(0);
		tb.op(setNumber).u16(0x800C).u16(7).op(transferFull).u16(0x800C).op(cmd::end);
		const Blob tf = tb.done();
		for (const bool full : {false, true}) {
			script::ScriptState ts;
			script::Input in;
			in.transferFull = full;
			PT_CHECK(script::start(ts, one(tf), {0, 0, 0}) && script::step(ts, commands, one(tf), in) &&
					 ts.contexts.empty() && script::variable(ts, 0x800C) == (full ? 1 : 0));
		}
		script::ScriptState none;
		PT_CHECK(!runAll(none, tf));
	}
	// 785 and 786 ask the field to add and remove people of the zone's own list, in order, by a value each, in the same
	// frame; more than 19 at once is refused (tools/harness/script_listed_people.py).
	{
		Builder lp(1);
		lp.entry(0);
		lp.op(setNumber).u16(0x8004).u16(132);
		lp.op(addListedPerson).u16(131).op(addListedPerson).u16(0x8004).op(removeListedPerson).u16(131).op(cmd::end);
		script::ScriptState ls;
		PT_CHECK(runAll(ls, lp.done()) && ls.contexts.empty());
		PT_CHECK((ls.listedPeople == std::vector<script::ListedPerson>{{131, false}, {132, false}, {131, true}}));
		PT_CHECK(script::load(script::save(ls)) == ls);
		Builder many(1);
		many.entry(0);
		for (std::size_t i = 0; i <= script::kListedPeople; ++i) {
			many.op(addListedPerson).u16(128);
		}
		many.op(cmd::end);
		script::ScriptState full;
		PT_CHECK(!runAll(full, many.done()) && full.listedPeople.size() == script::kListedPeople);
	}
	// 808 asks for Giratina's forms, by the held item for 0, else the other form; its operand is a value, and the
	// script goes on in the next frame (tools/harness/script_form.py).
	{
		const auto asked = [&](std::uint16_t operand) {
			Builder gb(1);
			gb.entry(0);
			gb.op(giratinaForms).u16(operand).op(cmd::end);
			const Blob formf = gb.done();
			script::ScriptState gs;
			PT_CHECK(script::setVariable(gs, 0x8004, 1));
			int frames = 0;
			bool ran = script::start(gs, one(formf), {0, 0, 0}) && script::step(gs, commands, one(formf), {}).has_value();
			while (ran && !gs.contexts.empty() && frames < 10) {
				PT_CHECK(script::load(script::save(gs)) == gs);
				ran = script::step(gs, commands, one(formf), {}).has_value();
				++frames;
			}
			return std::pair{gs.giratinaForms, ran ? frames : -1};
		};
		using script::GiratinaForms;
		PT_CHECK((asked(0) == std::pair{std::optional{GiratinaForms::ByItem}, 1}));
		PT_CHECK((asked(1) == std::pair{std::optional{GiratinaForms::Other}, 1}));
		PT_CHECK((asked(2) == std::pair{std::optional{GiratinaForms::Other}, 1}));
		PT_CHECK((asked(0x8004) == std::pair{std::optional{GiratinaForms::Other}, 1}));
	}
	// 373 makes the map block room N's walkways at rotation 2, 1 or 0, or 0 on the room's row (z 14, 21 or 25); 374
	// turns them a quarter on, a quarter back or a half at once and goes on 34 or 66 frames later
	// (tools/harness/script_walkways.py).
	{
		using script::Walkways;
		const auto walked = [&](std::uint8_t room, std::uint16_t z, std::optional<std::uint8_t> turn) {
			Builder wb(1);
			wb.entry(0);
			wb.op(setUpWalkways).u8(room);
			if (turn) {
				wb.op(turnWalkways).u8(*turn);
			}
			wb.op(cmd::end);
			const Blob wf = wb.done();
			script::ScriptState ws;
			ws.tramStop = 1;
			script::Input at;
			at.playerAt = std::array<std::uint16_t, 2>{0, z};
			int frames = 0;
			bool ran = script::start(ws, one(wf), {0, 0, 0}) && script::step(ws, commands, one(wf), at).has_value();
			if (turn && ran) {
				PT_CHECK(ws.walkways && ws.walkways->turn == (script::WalkwayTurn{*turn, 0}));
				PT_CHECK((ws.sounds == std::vector<std::uint16_t>{script::kWalkwayTurnSound}));
			}
			while (ran && !ws.contexts.empty() && frames < 100) {
				PT_CHECK(script::load(script::save(ws)) == ws);
				ran = script::step(ws, commands, one(wf), at).has_value();
				++frames;
				// The turn lasts as long as the wait: gone in the step the script goes on in.
				if (turn && ws.walkways) {
					PT_CHECK(ws.contexts.empty() ? !ws.walkways->turn
												 : ws.walkways->turn && ws.walkways->turn->elapsed == frames);
				}
			}
			ran = ran && ws.contexts.empty() && !ws.tramStop;
			return std::tuple{ran, ws.walkways, frames};
		};
		const auto turned = [](std::uint8_t room, std::uint8_t rotation, int frames) {
			return std::tuple{true, std::optional{Walkways{room, rotation}}, frames};
		};
		PT_CHECK(walked(0, 0, std::nullopt) == turned(0, 2, 0) && walked(1, 0, std::nullopt) == turned(1, 1, 0));
		PT_CHECK(walked(2, 0, std::nullopt) == turned(2, 0, 0) && walked(0, 14, std::nullopt) == turned(0, 0, 0));
		PT_CHECK(walked(1, 21, std::nullopt) == turned(1, 0, 0) && walked(2, 25, std::nullopt) == turned(2, 0, 0));
		PT_CHECK(walked(1, 14, std::nullopt) == turned(1, 1, 0));
		PT_CHECK(walked(1, 0, 0) == turned(1, 2, 34) && walked(0, 0, 0) == turned(0, 3, 34));
		PT_CHECK(walked(2, 0, 2) == turned(2, 2, 66) && walked(1, 0, 1) == turned(1, 0, 34));
		PT_CHECK(walked(1, 21, 1) == turned(1, 3, 34) && walked(1, 21, 2) == turned(1, 2, 66));
		PT_CHECK(!std::get<0>(walked(1, 0, 3)) && !std::get<0>(walked(3, 0, std::nullopt)));
		Builder alone(1);
		alone.entry(0);
		alone.op(turnWalkways).u8(0).op(cmd::end);
		script::ScriptState none;
		PT_CHECK(!runAll(none, alone.done()));
		Builder nofield(1);
		nofield.entry(0);
		nofield.op(setUpWalkways).u8(0).op(cmd::end);
		script::ScriptState noField;
		PT_CHECK(!runAll(noField, nofield.done()));
	}
	// 603 sets up the zone's lift at floor 0 when the player arrived at its row's z, else floor 1; 604 rides it to the
	// other floor in 262 frames on Iron Island and 166 for the League's first, whose lift at floor 1 stays 2 frames
	// (tools/harness/script_lift_ride.py).
	{
		Builder lb(1);
		lb.entry(0);
		lb.op(setUpLift).op(rideLift).op(cmd::end);
		const Blob liftf = lb.done();
		const auto rode = [&](std::uint16_t zone, std::uint16_t z, script::ScriptState &ls) {
			script::Input at;
			at.zone = zone;
			at.playerAt = std::array<std::uint16_t, 2>{11, z};
			int frames = 0;
			if (!script::start(ls, one(liftf), {0, 0, 0})) {
				return -1;
			}
			while (!ls.contexts.empty() && frames < 400 && script::step(ls, commands, one(liftf), at)) {
				++frames;
			}
			return ls.contexts.empty() ? frames : -1;
		};
		using Lift = script::ScriptState::Lift;
		script::ScriptState iron;
		PT_CHECK(rode(291, 23, iron) == 263 && (iron.rideLift == Lift{0, 0}));
		PT_CHECK(script::load(script::save(iron)) == iron);
		script::ScriptState below;
		PT_CHECK(rode(291, 26, below) == 263 && (below.rideLift == Lift{0, 1}));
		script::ScriptState league;
		PT_CHECK(rode(176, 15, league) == 167 && (league.rideLift == Lift{3, 1}));
		script::ScriptState stays;
		PT_CHECK(rode(176, 16, stays) == 3 && (stays.rideLift == Lift{3, 1}));
		script::ScriptState noLift;
		PT_CHECK(rode(3, 15, noLift) == -1);
		Builder rb(1);
		rb.entry(0);
		rb.op(rideLift).op(cmd::end);
		const Blob ridef = rb.done();
		script::ScriptState none;
		PT_CHECK(script::start(none, one(ridef), {0, 0, 0}) && !script::step(none, commands, one(ridef), {}));
	}
	// 447: 1 when the Day Care has an egg waiting, else 0, in the same frame (tools/harness/script_egg_waiting.py).
	// With no save it stops the script.
	{
		Builder eb(1);
		eb.entry(0);
		eb.op(eggWaiting).u16(0x8000).op(cmd::end);
		const Blob eggf = eb.done();
		for (const bool waiting : {false, true}) {
			script::Input in;
			in.eggWaiting = waiting;
			script::ScriptState es;
			PT_CHECK(script::start(es, one(eggf), {0, 0, 0}) && script::step(es, commands, one(eggf), in));
			PT_CHECK(es.contexts.empty() && *script::variable(es, 0x8000) == (waiting ? 1 : 0));
		}
		script::ScriptState bare;
		PT_CHECK(script::start(bare, one(eggf), {0, 0, 0}) && !script::step(bare, commands, one(eggf), {}));
	}
	// 594: the empty box slots, 540 less the filled, in the same frame (tools/harness/script_free_box_slots.py). With
	// no boxes, or more filled slots than there are, it stops the script.
	{
		Builder fb(1);
		fb.entry(0);
		fb.op(freeBoxSlots).u16(0x8000).op(cmd::end);
		const Blob freef = fb.done();
		const auto freeSlots = [&](std::optional<std::uint16_t> filled) -> std::optional<std::uint16_t> {
			script::Input in;
			in.filledBoxSlots = filled;
			script::ScriptState fs;
			if (!script::start(fs, one(freef), {0, 0, 0}) || !script::step(fs, commands, one(freef), in) ||
				!fs.contexts.empty()) {
				return std::nullopt;
			}
			return *script::variable(fs, 0x8000);
		};
		PT_CHECK(freeSlots(0) == 540 && freeSlots(1) == 539 && freeSlots(30) == 510 && freeSlots(540) == 0);
		PT_CHECK(!freeSlots(541) && !freeSlots(std::nullopt));
	}
	// 514 starts (0) or ends (1) a Great Marsh visit and any other byte does nothing; 795 gives the visit's catches,
	// record byte 7; each in the same frame (tools/harness/script_marsh.py).
	{
		const auto marshed = [&](std::uint8_t mode) {
			Builder mb(1);
			mb.entry(0);
			mb.op(visitMarsh).u8(mode).op(marshCatches).u16(0x8000).op(cmd::end);
			const Blob marshf = mb.done();
			script::ScriptState ms;
			ms.marsh = script::Marsh{7, 5, {0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 3}};
			const bool flagWas = mode != 0;
			PT_CHECK(script::setFlag(ms, script::kMarshFlag, flagWas));
			PT_CHECK(script::start(ms, one(marshf), {0, 0, 0}) && script::step(ms, commands, one(marshf), {}));
			PT_CHECK(ms.contexts.empty());
			return std::pair{ms, *script::variable(ms, 0x8000)};
		};
		const auto [started, startCatches] = marshed(0);
		PT_CHECK((started.marsh == script::Marsh{30, 0, {1, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 0}}));
		PT_CHECK(*script::flag(started, script::kMarshFlag) && startCatches == 0);
		const auto [ended, endCatches] = marshed(1);
		PT_CHECK((ended.marsh == script::Marsh{0, 0, {0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 3}}));
		PT_CHECK(!*script::flag(ended, script::kMarshFlag) && endCatches == 3);
		const auto [kept, keptCatches] = marshed(2);
		PT_CHECK((kept.marsh == script::Marsh{7, 5, {0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 3}}));
		PT_CHECK(*script::flag(kept, script::kMarshFlag) && keptCatches == 3);
	}
	// 512 gives the previous zone; 284 the floor of the return zone, 1 for a zone of no lift
	// (tools/harness/script_zones.py).
	{
		const auto ran = [&](std::uint16_t previous, std::uint16_t back) {
			Builder zb(1);
			zb.entry(0);
			zb.op(previousZone).u16(0x8000).op(floorFrom).u16(0x8001).op(cmd::end);
			const Blob zonef = zb.done();
			script::Input in;
			in.previousZone = previous;
			in.returnZone = back;
			script::ScriptState zs;
			PT_CHECK(script::start(zs, one(zonef), {0, 0, 0}) && script::step(zs, commands, one(zonef), in));
			return std::pair{*script::variable(zs, 0x8000), *script::variable(zs, 0x8001)};
		};
		PT_CHECK((ran(412, 139) == std::pair<std::uint16_t, std::uint16_t>{412, 2}));
		PT_CHECK((ran(0x1234, 566) == std::pair<std::uint16_t, std::uint16_t>{0x1234, 5}));
		PT_CHECK(ran(0, 1).second == 1 && ran(0, 11).second == 3 && ran(0, 164).second == 0 && ran(0, 462).second == 0);
	}
	// 114 opens the money box at a tile (values or variables), 116 asks for the amount again and 115 closes it, each
	// going on at once; a box that would leave the screen, or 115 and 116 with none open, stop the script
	// (tools/harness/script_moneybox.py).
	{
		const auto ran = [&](const std::function<void(Builder &)> &body) {
			Builder mb(1);
			mb.entry(0);
			body(mb);
			mb.op(cmd::end);
			const Blob boxf = mb.done();
			script::ScriptState bs;
			const bool ok = script::start(bs, one(boxf), {0, 0, 0}) && script::step(bs, commands, one(boxf)).has_value();
			return ok ? std::optional{bs} : std::nullopt;
		};
		const auto open = ran([&](Builder &b) {
			b.op(setNumber).u16(0x8004).u16(21).op(openMoneyBox).u16(0x8004).u16(3).op(redrawMoneyBox).op(redrawMoneyBox);
		});
		PT_CHECK(open && open->contexts.empty() && (open->moneyBox == script::ScriptState::MoneyBox{21, 3, 2}));
		PT_CHECK(open && script::load(script::save(*open)) == *open);
		const auto closed = ran([&](Builder &b) { b.op(openMoneyBox).u16(20).u16(1).op(closeMoneyBox); });
		PT_CHECK(closed && !closed->moneyBox);
		PT_CHECK(!ran([&](Builder &b) { b.op(openMoneyBox).u16(22).u16(1); }));
		PT_CHECK(!ran([&](Builder &b) { b.op(openMoneyBox).u16(0).u16(1); }));
		PT_CHECK(!ran([&](Builder &b) { b.op(closeMoneyBox); }) && !ran([&](Builder &b) { b.op(redrawMoneyBox); }));
		// 117-119 keep the coins box as the money box, 2 rows high, beside it (tools/harness/script_coinbox.py).
		const auto coins = ran([&](Builder &b) {
			b.op(openMoneyBox).u16(20).u16(1).op(openCoinBox).u16(20).u16(21).op(redrawCoinBox);
		});
		PT_CHECK(coins && (coins->coinBox == script::ScriptState::MoneyBox{20, 21, 1}) && coins->moneyBox);
		PT_CHECK(coins && script::load(script::save(*coins)) == *coins);
		const auto noCoins = ran([&](Builder &b) { b.op(openCoinBox).u16(20).u16(1).op(closeCoinBox); });
		PT_CHECK(noCoins && !noCoins->coinBox);
		PT_CHECK(!ran([&](Builder &b) { b.op(openCoinBox).u16(20).u16(22); }));
		PT_CHECK(!ran([&](Builder &b) { b.op(closeCoinBox); }) && !ran([&](Builder &b) { b.op(redrawCoinBox); }));
	}
	// 401 opens the party screen as 677 does; 403 then gives the member picked, or kNoPartyPick
	// (tools/harness/script_partypick.py).
	for (const std::optional<std::uint8_t> picked : {std::optional<std::uint8_t>{1}, std::optional<std::uint8_t>{}}) {
		Builder pf(1);
		pf.entry(0);
		pf.op(openPlainPick).op(partyPick).u16(0x800C).op(cmd::end);
		const Blob pickf = pf.done();
		script::ScriptState ps;
		PT_CHECK(script::start(ps, one(pickf), {0, 0, 0}) && script::step(ps, commands, one(pickf)) && ps.partyScreen);
		PT_CHECK(script::step(ps, commands, one(pickf)) && ps.contexts.size() == 1);
		PT_CHECK(script::choosePartyMember(ps, picked) && script::step(ps, commands, one(pickf)) && ps.contexts.empty());
		PT_CHECK(script::variable(ps, 0x800C) == picked.value_or(script::kNoPartyPick));
	}
	// 550-554, 677 and 403: a trade loaded by number, the wanted species, a party pick, the trade asked for and held
	// until it is made and its demo over, and the record let go.
	{
		const std::array<std::uint16_t, script::kTradeCount> wants{66, 418, 308, 456};
		script::Input in;
		in.tradeWanted = wants;
		Builder tr(1);
		tr.entry(0);
		tr.op(loadTrade).u8(2);
		tr.op(tradeWanted).u16(0x8005);
		tr.op(openPartyPick);
		tr.op(partyPick).u16(0x800C);
		tr.op(makeTrade).u16(0x800C);
		tr.op(endTrade);
		tr.op(tradeWanted).u16(0x8005);
		tr.op(cmd::end);
		const Blob trf = tr.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(trf), {0, 0, 0}) && script::step(e, commands, one(trf), in));
		PT_CHECK(e.trade == 2 && script::variable(e, 0x8005) == 308 && e.partyScreen);
		PT_CHECK(script::load(script::save(e)) == e);
		PT_CHECK(!script::choosePartyMember(e, 6) && script::choosePartyMember(e, 3));
		PT_CHECK(!script::choosePartyMember(e, 3));  // closed
		PT_CHECK(script::step(e, commands, one(trf), in));
		PT_CHECK(script::variable(e, 0x800C) == 3 && e.tradeDemo && e.tradeDemo->trade == 2 && e.tradeDemo->slot == 3);
		PT_CHECK(!e.contexts.empty());
		script::tradeFrame(e);  // not made yet: nothing counts
		PT_CHECK(e.tradeDemo && e.tradeDemo->frames == 0);
		PT_CHECK(!script::tradeMade(e, 74, 308, std::vector<std::uint16_t>(12), {}));
		PT_CHECK(script::tradeMade(e, 74, 308, {0x12C, 0x13D}, {0x131}) && !script::tradeMade(e, 74, 308, {}, {}));
		PT_CHECK(script::load(script::save(e)) == e);
		// 553 ran on step 0 and the trade was made then; 554 runs on step kTradeFrames.
		for (std::uint16_t frame = 1; frame < script::kTradeFrames; ++frame) {
			PT_CHECK(script::step(e, commands, one(trf), in) && e.tradeDemo);
			script::tradeFrame(e);
		}
		PT_CHECK(!e.tradeDemo && e.trade);
		// After 554, 552 has no record to read: the game reads a freed block.
		PT_CHECK(!script::step(e, commands, one(trf), in));
		// Left with no member, 403 gives 0xFF, which 553 refuses as a slot; a trade past the records given is refused, as
		// 553 with none loaded.
		script::ScriptState cancel;
		PT_CHECK(script::start(cancel, one(trf), {0, 0, 0}) && script::step(cancel, commands, one(trf), in));
		PT_CHECK(script::choosePartyMember(cancel, std::nullopt) && !script::step(cancel, commands, one(trf), in));
		PT_CHECK(script::variable(cancel, 0x800C) == script::kNoPartyPick);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(trf), {0, 0, 0}) && !script::step(none, commands, one(trf), {}));
		Builder bare(1);
		bare.entry(0);
		bare.op(makeTrade).u16(0);
		bare.op(cmd::end);
		const Blob baref = bare.done();
		script::ScriptState noTrade;
		PT_CHECK(script::start(noTrade, one(baref), {0, 0, 0}) && !script::step(noTrade, commands, one(baref), in));
	}
	// 701 and 792 ask for a wild battle (species and level values, the level's low byte) and wait for it; 236 then
	// reads it (tools/harness/script_wildbattle.py, script_wild_special.py).
	for (const std::uint16_t op : {wildBattle, specialWildBattle}) {
		Builder wb(1);
		wb.entry(0);
		wb.op(setNumber).u16(0x8004).u16(425);
		wb.op(op).u16(0x8004).u16(0x10F);
		wb.op(notLost).u16(0x800C);
		wb.op(cmd::end);
		const Blob wbf = wb.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(wbf), {0, 0, 0}) && script::step(e, commands, one(wbf)));
		PT_CHECK(e.battle && e.battle->wildSpecies == 425 && e.battle->wildLevel == 15 && e.battle->enemy1 == 0);
		PT_CHECK(script::load(script::save(e)) == e);
		PT_CHECK(script::step(e, commands, one(wbf)) && !e.contexts.empty());
		e.battle.reset();
		e.battleResult = script::battleEnd::kRan;
		PT_CHECK(script::step(e, commands, one(wbf)) && script::variable(e, 0x800C) == 1);
	}
	// 441 gives a party member's friendship (the slot a value); a slot past the party is refused.
	{
		Builder fr(1);
		fr.entry(0);
		fr.op(setNumber).u16(0x8000).u16(1);
		fr.op(friendship).u16(0x800C).u16(0x8000);
		fr.op(friendship).u16(0x800D).u16(0);
		fr.op(cmd::end);
		const Blob frf = fr.done();
		script::Input in;
		in.partyFriendship = std::vector<std::uint8_t>{70, 160};
		script::ScriptState e;
		PT_CHECK(script::start(e, one(frf), {0, 0, 0}) && script::step(e, commands, one(frf), in));
		PT_CHECK(script::variable(e, 0x800C) == 160 && script::variable(e, 0x800D) == 70);
		in.partyFriendship = std::vector<std::uint8_t>{70};
		script::ScriptState beyond;
		PT_CHECK(script::start(beyond, one(frf), {0, 0, 0}) && !script::step(beyond, commands, one(frf), in));
		script::ScriptState none;
		PT_CHECK(script::start(none, one(frf), {0, 0, 0}) && !script::step(none, commands, one(frf), {}));
	}
	// 641 gives a party member's condition, the slot and the condition values; a slot past the party or a condition
	// past the five is refused (tools/harness/script_condition.py).
	{
		const auto conditionOf = [&](std::uint16_t slot, std::uint16_t which,
									 std::optional<std::vector<std::array<std::uint8_t, script::kConditions>>> party)
			-> std::optional<std::uint16_t> {
			Builder cb(1);
			cb.entry(0);
			cb.op(setNumber).u16(0x8000).u16(slot);
			cb.op(condition).u16(0x8000).u16(which).u16(0x800C).op(cmd::end);
			const Blob conditionf = cb.done();
			script::Input in;
			in.partyConditions = std::move(party);
			script::ScriptState cs;
			if (!script::start(cs, one(conditionf), {0, 0, 0}) || !script::step(cs, commands, one(conditionf), in)) {
				return std::nullopt;
			}
			return *script::variable(cs, 0x800C);
		};
		const std::vector<std::array<std::uint8_t, script::kConditions>> two{{1, 2, 3, 4, 5}, {10, 20, 30, 40, 255}};
		PT_CHECK(conditionOf(0, 0, two) == 1 && conditionOf(0, 4, two) == 5 && conditionOf(1, 2, two) == 30);
		PT_CHECK(conditionOf(1, 4, two) == 255);
		PT_CHECK(!conditionOf(2, 0, two) && !conditionOf(0, 5, two) && !conditionOf(0, 0, std::nullopt));
	}
	// 133 answers whether section 12's store has a free byte, its two values unused; 586 gives the count's low 16
	// of its low 20 bits. Both fail with no save.
	{
		Builder sr(1);
		sr.entry(0);
		sr.op(storeRoom).u16(0x8001).u16(7).u16(0x800C);
		sr.op(section12Count).u16(0x800D);
		sr.op(cmd::end);
		const Blob srf = sr.done();
		for (const auto &[room, count, low] :
			 {std::tuple{true, 0u, 0}, {false, 0xFFF00123u, 0x123}, {true, 0x10123u, 0x123}}) {
			script::Input in;
			in.storeRoom = room;
			in.section12Count = count;
			script::ScriptState e;
			PT_CHECK(script::start(e, one(srf), {0, 0, 0}) && script::step(e, commands, one(srf), in));
			PT_CHECK(script::variable(e, 0x800C) == room && script::variable(e, 0x800D) == low);
		}
		script::Input roomOnly;
		roomOnly.storeRoom = true;
		script::ScriptState noCount;
		PT_CHECK(script::start(noCount, one(srf), {0, 0, 0}) && !script::step(noCount, commands, one(srf), roomOnly));
		script::ScriptState none;
		PT_CHECK(script::start(none, one(srf), {0, 0, 0}) && !script::step(none, commands, one(srf), {}));
	}
	// 714 counts the Eterna Gym's turns in 0x404B and waits for the field to show each; at 4 it waits one pass and
	// changes nothing. 713 changes nothing the engine keeps.
	{
		Builder gy(1);
		gy.entry(0);
		gy.op(resetGym);
		gy.op(turnGym);
		gy.op(setNumber).u16(0x8000).u16(1);
		gy.op(cmd::end);
		const Blob gyf = gy.done();
		for (const std::uint16_t count : {std::uint16_t{0}, std::uint16_t{3}}) {
			script::ScriptState e;
			PT_CHECK(script::setVariable(e, script::kGymTurnVariable, count).has_value());
			PT_CHECK(script::start(e, one(gyf), {0, 0, 0}) && script::step(e, commands, one(gyf), {}));
			PT_CHECK(e.gymTurn == count + 1 && script::variable(e, script::kGymTurnVariable) == count + 1);
			PT_CHECK(script::load(script::save(e)) == e);
			PT_CHECK(script::step(e, commands, one(gyf), {}) && script::variable(e, 0x8000) == 0);
			e.gymTurn.reset();
			PT_CHECK(script::step(e, commands, one(gyf), {}) && script::variable(e, 0x8000) == 1 && e.contexts.empty());
		}
		script::ScriptState last;
		PT_CHECK(script::setVariable(last, script::kGymTurnVariable, script::kGymTurns).has_value());
		PT_CHECK(script::start(last, one(gyf), {0, 0, 0}) && script::step(last, commands, one(gyf), {}));
		PT_CHECK(!last.gymTurn && script::variable(last, script::kGymTurnVariable) == script::kGymTurns);
		PT_CHECK(script::variable(last, 0x8000) == 0);
		PT_CHECK(script::step(last, commands, one(gyf), {}) && script::variable(last, 0x8000) == 0);
		PT_CHECK(script::step(last, commands, one(gyf), {}) && script::variable(last, 0x8000) == 1);
	}
	// 839 buffers a floor's name, the basement entry 121 for floor 0 and 116-120 for 1-5, and a floor past 5 fails;
	// 835 an entry of bank 387 (tools/harness/script_buffer_floor.py).
	{
		const auto buffered = [&](std::uint8_t floor) {
			Builder fb(1);
			fb.entry(0);
			fb.op(bufferFloor).u8(1).u8(floor).op(bufferAccessoryWithArticle).u8(2).u16(7).op(cmd::end);
			const Blob ff = fb.done();
			script::ScriptState fs;
			const bool ok = script::start(fs, one(ff), {0, 0, 0}) && script::step(fs, commands, one(ff), {});
			return ok ? std::optional{fs} : std::nullopt;
		};
		const auto basement = buffered(0), top = buffered(5);
		PT_CHECK(basement && basement->buffers[1] == script::Text::FloorName && basement->bufferValues[1] == 121);
		PT_CHECK(top && top->bufferValues[1] == 120 && top->buffers[2] == script::Text::AccessoryWithArticle);
		PT_CHECK(top && top->bufferValues[2] == 7 && script::load(script::save(*top)) == *top && !buffered(6));
	}
	// 208 buffers a member's species name and 215 an entry of bank 457 (each a value); 448 answers whether a member
	// that is not an egg (species 0 here) is of the species.
	{
		Builder pn(1);
		pn.entry(0);
		pn.op(setNumber).u16(0x8000).u16(1);
		pn.op(bufferMemberSpecies).u8(3).u16(0x8000);
		pn.op(bufferAppName).u8(2).u16(5);
		pn.op(partyHasSpecies).u16(0x800C).u16(390);
		pn.op(partyHasSpecies).u16(0x800D).u16(0);
		pn.op(cmd::end);
		const Blob pnf = pn.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387, 390, 0};
		script::ScriptState e;
		PT_CHECK(script::start(e, one(pnf), {0, 0, 0}) && script::step(e, commands, one(pnf), in));
		PT_CHECK(e.buffers[3] == script::Text::SpeciesName && e.bufferValues[3] == 390);
		PT_CHECK(e.buffers[2] == script::Text::AppName && e.bufferValues[2] == 5);
		PT_CHECK(script::variable(e, 0x800C) == 1 && script::variable(e, 0x800D) == 0 && e.contexts.empty());
		PT_CHECK(script::load(script::save(e)) == e);
		in.partySpecies = std::vector<std::uint16_t>{387};
		script::ScriptState beyond;
		PT_CHECK(script::start(beyond, one(pnf), {0, 0, 0}) && !script::step(beyond, commands, one(pnf), in));
		script::ScriptState none;
		PT_CHECK(script::start(none, one(pnf), {0, 0, 0}) && !script::step(none, commands, one(pnf), {}));
	}
	// 610 answers whether a member is of the species (a value) and goes on a frame later; 811 whether a member of
	// species 486 that is not an egg has its event bit, at once (tools/harness/script_has_species.py and
	// script_event_member.py).
	{
		const auto has = [&](std::uint16_t species, std::optional<std::vector<std::uint16_t>> party) {
			Builder hb(1);
			hb.entry(0);
			hb.op(hasSpecies).u16(species).u16(0x800C).op(cmd::end);
			const Blob hf = hb.done();
			script::Input in;
			in.partySpecies = party;
			script::ScriptState hs;
			PT_CHECK(script::setVariable(hs, 0x8004, 390));
			int frames = 0;
			bool ran = script::start(hs, one(hf), {0, 0, 0}) && script::step(hs, commands, one(hf), in).has_value();
			while (ran && !hs.contexts.empty() && frames < 10) {
				PT_CHECK(script::load(script::save(hs)) == hs);
				ran = script::step(hs, commands, one(hf), in).has_value();
				++frames;
			}
			return ran ? std::pair{*script::variable(hs, 0x800C), frames} : std::pair{std::uint16_t{0xFFFF}, -1};
		};
		const std::vector<std::uint16_t> two{387, 390};
		PT_CHECK((has(390, two) == std::pair{std::uint16_t{1}, 1}));
		PT_CHECK((has(387, two) == std::pair{std::uint16_t{1}, 1}));
		PT_CHECK((has(25, two) == std::pair{std::uint16_t{0}, 1}));
		PT_CHECK((has(0x8004, two) == std::pair{std::uint16_t{1}, 1}));
		PT_CHECK((has(390, std::vector<std::uint16_t>{}) == std::pair{std::uint16_t{0}, 1}));
		PT_CHECK(has(390, std::nullopt).second == -1);
		const auto event = [&](std::vector<std::uint16_t> party, std::optional<std::uint8_t> slots) {
			Builder eb(1);
			eb.entry(0);
			eb.op(hasEventMember).u16(0x800C).op(cmd::end);
			const Blob ef = eb.done();
			script::Input in;
			in.partySpecies = party;
			in.partyEventSlots = slots;
			script::ScriptState es;
			const bool ran = script::start(es, one(ef), {0, 0, 0}) && script::step(es, commands, one(ef), in);
			return ran && es.contexts.empty() ? std::optional{*script::variable(es, 0x800C)} : std::nullopt;
		};
		PT_CHECK(event({387, 486}, 0) == 0);
		PT_CHECK(event({387, 486}, 0b10) == 1);
		PT_CHECK(event({486, 387}, 0b01) == 1);
		PT_CHECK(event({387, 0}, 0b10) == 0);  // an egg
		PT_CHECK(event({387, 485}, 0b10) == 0);
		PT_CHECK(event({387, 485}, 0b01) == 0);
		PT_CHECK(!event({486}, std::nullopt));
		// 695: 1 when a member's data is marked bad (tools/harness/script_bad_egg.py).
		const auto bad = [&](std::optional<std::uint8_t> slots) {
			Builder bb(1);
			bb.entry(0);
			bb.op(hasBadEgg).u16(0x800C).op(cmd::end);
			const Blob bf = bb.done();
			script::Input in;
			in.partyBadSlots = slots;
			script::ScriptState bs;
			const bool ran = script::start(bs, one(bf), {0, 0, 0}) && script::step(bs, commands, one(bf), in);
			return ran && bs.contexts.empty() ? std::optional{*script::variable(bs, 0x800C)} : std::nullopt;
		};
		PT_CHECK(bad(0) == 0 && bad(0b10) == 1 && bad(0b1) == 1 && !bad(std::nullopt));
	}
	// 726 asks for the extra save data while it is not made and waits until it is; made, it does nothing
	// (tools/harness/script_save_bit.py).
	{
		Builder xb(1);
		xb.entry(0);
		xb.op(makeExtraSave).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob xf = xb.done();
		script::Input made;
		made.extraSaveMade = true;
		script::ScriptState done;
		PT_CHECK(script::start(done, one(xf), {0, 0, 0}) && script::step(done, commands, one(xf), made));
		PT_CHECK(done.contexts.empty() && !done.extraSaveAsked && script::variable(done, 0x4000) == 1);
		script::Input fresh;
		fresh.extraSaveMade = false;
		script::ScriptState xs;
		PT_CHECK(script::start(xs, one(xf), {0, 0, 0}) && script::step(xs, commands, one(xf), fresh));
		PT_CHECK(xs.extraSaveAsked && xs.contexts.size() == 1 && script::load(script::save(xs)) == xs);
		PT_CHECK(script::step(xs, commands, one(xf), fresh) && xs.contexts.size() == 1);
		xs.extraSaveAsked = false;
		PT_CHECK(script::step(xs, commands, one(xf), made) && xs.contexts.empty());
		PT_CHECK(script::variable(xs, 0x4000) == 1);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(xf), {0, 0, 0}) && !script::step(none, commands, one(xf), {}));
	}
	// 583 gives the first party slot that is not an egg (species 0 here), or 0 with none.
	{
		Builder fe(1);
		fe.entry(0);
		fe.op(firstNotEgg).u16(0x8000);
		fe.op(cmd::end);
		const Blob fef = fe.done();
		for (const auto &[party, slot] : {std::pair{std::vector<std::uint16_t>{0, 0, 25}, 2}, {{387}, 0}, {{0}, 0}, {{}, 0}}) {
			script::Input in;
			in.partySpecies = party;
			script::ScriptState e;
			PT_CHECK(script::start(e, one(fef), {0, 0, 0}) && script::step(e, commands, one(fef), in));
			PT_CHECK(script::variable(e, 0x8000) == slot);
		}
		script::ScriptState none;
		PT_CHECK(script::start(none, one(fef), {0, 0, 0}) && !script::step(none, commands, one(fef), {}));
	}
	// 409 gives 0 when the slot in a variable is the player's own Pokémon, else 1 (tools/harness/script_owner.py).
	{
		Builder ow(1);
		ow.entry(0);
		ow.op(setNumber).u16(0x8005).u16(1);
		ow.op(notPlayersMember).u16(0x8005).u16(0x800C);
		ow.op(setNumber).u16(0x8005).u16(2);
		ow.op(notPlayersMember).u16(0x8005).u16(0x800D);
		ow.op(cmd::end);
		const Blob npf = ow.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387, 390, 25};
		in.playersSlots = 0b101;
		script::ScriptState e;
		PT_CHECK(script::start(e, one(npf), {0, 0, 0}) && script::step(e, commands, one(npf), in));
		PT_CHECK(script::variable(e, 0x800C) == 1 && script::variable(e, 0x800D) == 0 && e.contexts.empty());
		in.partySpecies = std::vector<std::uint16_t>{387, 390};
		script::ScriptState beyond;
		PT_CHECK(script::start(beyond, one(npf), {0, 0, 0}) && !script::step(beyond, commands, one(npf), in));
		script::ScriptState none;
		PT_CHECK(script::start(none, one(npf), {0, 0, 0}) && !script::step(none, commands, one(npf), {}));
	}
	// 108 asks the field to keep a person (a value) across a walk into another zone, or let them go.
	{
		Builder kp(1);
		kp.entry(0);
		kp.op(setNumber).u16(0x8004).u16(3);
		kp.op(keepPerson).u16(0x8004).u8(1);
		kp.op(keepPerson).u16(2).u8(0);
		kp.op(cmd::end);
		const Blob kpf = kp.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(kpf), {0, 0, 0}) && script::step(e, commands, one(kpf)));
		PT_CHECK((e.keeps == std::vector<script::KeepSet>{{3, true}, {2, false}}));
		PT_CHECK(script::load(script::save(e)) == e);
	}
	// 609 names an accessory (a value) in a buffer (a byte); 200 0 drops 80's music and asks to get off the bike; 200 1
	// plays the bike's music and asks to get on (tools/harness/field_bike.py).
	{
		Builder ac(1);
		ac.entry(0);
		ac.op(setNumber).u16(0x8004).u16(95);
		ac.op(bufferAccessory).u8(1).u16(0x8004);
		ac.op(bike).u8(0);
		ac.op(cmd::end);
		script::ScriptState e;
		e.music = 1098;  // as 80 sets it
		PT_CHECK(runAll(e, ac.done()));
		PT_CHECK(e.buffers[1] == script::Text::AccessoryName && e.bufferValues[1] == 95 && !e.music && e.bikeAsked == false);
		PT_CHECK(script::load(script::save(e)) == e);
		Builder on(1);
		on.entry(0);
		on.op(bike).u8(1);
		on.op(cmd::end);
		script::ScriptState riding;
		PT_CHECK(runAll(riding, on.done()) && riding.music == 0x480 && riding.bikeAsked == true);
		PT_CHECK(script::load(script::save(riding)) == riding);
	}
	// 627 names a backdrop (a value) in a buffer (a byte) and goes on at the next frame
	// (tools/harness/script_backdrop_name.py).
	{
		Builder bk(1);
		bk.entry(0);
		bk.op(setNumber).u16(0x8004).u16(2).op(bufferBackdrop).u8(0).u16(0x8004).op(setNumber).u16(0x4000).u16(1);
		bk.op(cmd::end);
		const Blob bkf = bk.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(bkf), {0, 0, 0}) && script::step(e, commands, one(bkf), {}));
		PT_CHECK(e.buffers[0] == script::Text::BackdropName && e.bufferValues[0] == 2 && e.contexts.size() == 1);
		PT_CHECK(script::variable(e, 0x4000) == 0 && script::textBank(script::Text::BackdropName) == 388);
		PT_CHECK(script::step(e, commands, one(bkf), {}) && e.contexts.empty() && script::variable(e, 0x4000) == 1);
	}
	// 348 gives a badge (a value) for the field to add; 347 counts it as held at once. Badge 8 is refused.
	{
		Builder gb(1);
		gb.entry(0);
		gb.op(setNumber).u16(0x8005).u16(1);
		gb.op(giveBadge).u16(0x8005);
		gb.op(hasBadge).u16(1).u16(0x8004);
		gb.op(cmd::end);
		const Blob gbf = gb.done();
		script::ScriptState e;
		PT_CHECK(script::start(e, one(gbf), {0, 0, 0}) && script::step(e, commands, one(gbf), atCenter));
		PT_CHECK(e.badgesGiven == 0x02 && script::variable(e, 0x8004) == 1);
		PT_CHECK(script::load(script::save(e)) == e);
		Builder g8(1);
		g8.entry(0);
		g8.op(giveBadge).u16(8);
		g8.op(cmd::end);
		script::ScriptState none;
		PT_CHECK(!runAll(none, g8.done()) && none.badgesGiven == 0);
	}
	// 332 asks for the respawn id (a value or a variable) for the field to take.
	{
		Builder rb(1);
		rb.entry(0);
		rb.op(setNumber).u16(0x8004).u16(5);
		rb.op(setRespawn).u16(0x8004);
		rb.op(cmd::end);
		script::ScriptState e;
		PT_CHECK(runAll(e, rb.done()) && e.respawnGiven == 5);
		PT_CHECK(script::load(script::save(e)) == e);
	}

	// 105 writes the player's tile x and z; with no field it fails.
	Builder pt(1);
	pt.entry(0);
	pt.op(playerTile).u16(0x8004).u16(0x4080);
	pt.op(cmd::end);
	const Blob ptf = pt.done();
	script::ScriptState at;
	script::Input onField;
	onField.playerAt = std::array<std::uint16_t, 2>{300, 7};
	PT_CHECK(script::start(at, one(ptf), {0, 0, 0}) && script::step(at, commands, one(ptf), onField));
	PT_CHECK(at.contexts.empty() && script::variable(at, 0x8004) == 300 && script::variable(at, 0x4080) == 7);
	script::ScriptState noField;
	PT_CHECK(!runAll(noField, ptf));

	// 53 closes the window and keeps the message, whose picture stays; 52 drops both.
	Builder dw(1);
	dw.entry(0);
	dw.op(showMessage).u8(5);
	dw.op(dropWindow);
	dw.op(cmd::end);
	const Blob dwf = dw.done();
	script::ScriptState dropped;
	script::Input textOut;
	textOut.messageOut = true;
	PT_CHECK(script::start(dropped, one(dwf), {0, 0, 0}) && script::step(dropped, commands, one(dwf), textOut) &&
			 script::step(dropped, commands, one(dwf), textOut));
	PT_CHECK(dropped.contexts.empty() && !dropped.windowOpen && (dropped.message == script::Message{0, 5}));

	// 523 asks the field to settle the person talked to, and goes on.
	Builder st(1);
	st.entry(0);
	st.op(settleTalker);
	st.op(setNumber).u16(0x8004).u16(1);
	st.op(cmd::end);
	script::ScriptState settled;
	PT_CHECK(runAll(settled, st.done()) && settled.settleTalker && script::variable(settled, 0x8004) == 1);

	// Subtraction wraps at 16 bits.
	Builder w(1);
	w.entry(0);
	w.op(subtract).u16(0x4000).u16(1);
	w.op(cmd::end);
	const Blob wf = w.done();
	script::ScriptState t;
	PT_CHECK(runAll(t, wf));
	PT_CHECK(script::variable(t, 0x4000) == 0xFFFF);
}

// Every way a script can stop with an error, each naming what went wrong.
void errors() {
	const auto stops = [](Builder f, std::uint16_t command, bool isUnknown) {
		const Blob file = f.done();
		// start() walks the file first and refuses most of these, so the context is made by hand, at entry 0, to
		// reach the runner's own checks.
		script::ScriptState s;
		script::Context at;
		at.position = 6;
		s.contexts.push_back(at);
		script::Result<void> r;
		for (int frame = 0; frame < 4 && r && !s.contexts.empty(); ++frame)
			r = script::step(s, script::Commands::engine(), one(file));
		PT_CHECK(!r);
		if (!r) {
			PT_CHECK(r.error().command == command && r.error().unknown == isUnknown);
			PT_CHECK(r.error().message.contains(std::to_string(command)));
		}
		return s;
	};

	{
		Builder f(1);
		f.entry(0);
		f.op(setNumber).u16(0x4000).u16(1);
		f.op(unknown).u8(0).u16(0);
		f.op(cmd::end);
		auto s = stops(f, unknown, true);
		// The context stays, at the unknown command, after what ran before it.
		PT_CHECK(s.contexts.size() == 1 && s.contexts[0].position == 6 + 6);
		PT_CHECK(script::variable(s, 0x4000) == 1);
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(static_cast<std::uint16_t>(cmd::count));  // past the game's table
		stops(f, static_cast<std::uint16_t>(cmd::count), true);
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(cmd::jump);
		test::append32(f.b, 0x1000);
		stops(f, cmd::jump, false);
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(cmd::back);
		stops(f, cmd::back, false);
	}
	{
		Builder f(1);
		f.entry(0);
		f.label("again");
		f.op(cmd::call).to("again");  // calls itself until the stack is full
		stops(f, cmd::call, false);
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(cmd::jumpIf).u8(6).to("x");
		f.label("x");
		f.op(cmd::end);
		stops(f, cmd::jumpIf, false);
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(compareNumber).u16(0x100).u16(1);  // a number where a variable must be
		f.op(cmd::end);
		stops(f, compareNumber, false);
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(setFlag).u16(3000);  // between the saved and the temporary flags
		f.op(cmd::end);
		stops(f, setFlag, false);
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(setNumber).u16(0x4000);  // its last operand cut off
		stops(f, setNumber, false);
	}
	{
		// A loop that never yields fails at the frame's limit.
		Builder f(1);
		f.entry(0);
		f.label("top");
		f.op(cmd::jump).to("top");
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		auto r = script::step(s, script::Commands::engine(), one(file));
		PT_CHECK(!r && r.error().message.contains("without yielding"));
	}
	{
		script::ScriptState s;
		Builder f(1);
		f.entry(0);
		f.op(cmd::end);
		const Blob file = f.done();
		PT_CHECK(!script::start(s, one(file), {0, 0, 1}));
		PT_CHECK(!script::start(s, one(file), {1, 0, 0}));
		PT_CHECK(s.contexts.empty());
	}
}

// A meaning set beside the engine's that yields and waits: the context sits out its frames, others run.
void waits() {
	auto commands = script::Commands::engine();
	auto pause = static_cast<std::uint16_t>(formats::command::count - 1);  // the last command with no meaning yet
	while (std::ranges::contains(commands.known(), pause)) {
		--pause;
	}
	commands.set(pause, [](script::Machine &m) -> script::Result<script::Flow> {
		auto frames = m.u16();
		if (!frames) {
			return std::unexpected(frames.error());
		}
		m.context().wait = *frames;
		return script::Flow::Yield;
	});
	PT_CHECK(std::ranges::contains(commands.known(), pause));
	PT_CHECK(!std::ranges::contains(script::Commands::engine().known(), pause));

	Builder g(2);
	g.entry(0);
	g.op(pause).u16(2);
	g.op(setNumber).u16(0x4000).u16(1);
	g.op(cmd::end);
	g.entry(1);
	g.label("top");
	g.op(add).u16(0x4001).u16(1);
	g.op(compareNumber).u16(0x4001).u16(4);
	g.op(cmd::jumpIf).u8(1).to("out");
	g.op(pause).u16(0);
	g.op(cmd::jump).to("top");
	g.label("out");
	g.op(cmd::end);
	const Blob file = g.done();

	script::ScriptState s;
	PT_CHECK(script::start(s, one(file), {0, 0, 0}));
	PT_CHECK(script::start(s, one(file), {0, 0, 1}));
	std::vector<std::pair<std::uint16_t, std::uint16_t>> seen;
	for (int frame = 0; frame < 6; ++frame) {
		PT_CHECK(script::step(s, commands, one(file)));
		seen.emplace_back(*script::variable(s, 0x4000), *script::variable(s, 0x4001));
	}
	// Frame 0: entry 0 pauses for 2; entry 1 adds once and yields. Frames 1-2: entry 0 waits. Frame 3: it ends.
	const std::vector<std::pair<std::uint16_t, std::uint16_t>> expect = {{0, 1}, {0, 2}, {0, 3}, {1, 4}, {1, 4}, {1, 4}};
	PT_CHECK(seen == expect);
	PT_CHECK(s.contexts.empty());
}

// 44 asks for message n of the context's bank and waits until the box says it is out; 49 then waits for a press.
// Neither moves on early, and a press before 49 is not kept for it.
void messages() {
	Builder f(1);
	f.entry(0);
	f.op(holdPeople);
	f.op(facePlayer);
	f.op(showMessage).u8(5);
	f.op(waitPress);
	f.op(setNumber).u16(0x4000).u16(1);
	f.op(closeMessage);
	f.op(releasePeople);
	f.op(setNumber).u16(0x4001).u16(1);
	f.op(cmd::end);
	const Blob file = f.done();
	const auto commands = script::Commands::engine();
	script::ScriptState s;
	PT_CHECK(script::start(s, one(file), {0, 7, 0}));
	const auto at = [&](script::Input in) { PT_CHECK(script::step(s, commands, one(file), in)); };
	// 96 holds everyone and waits until no one is mid-step: a frame to clear the player's mark, then polls; the poll
	// that finds no one moving ends the frame (open-items.md, O34).
	at({});
	PT_CHECK(s.held && s.contexts[0].until == script::Until::Still && !s.message);
	at({false, false, true});  // the player's mark cleared
	PT_CHECK(s.contexts[0].until == script::Until::Still && !s.message);
	at({true, true, false});  // someone mid-step
	PT_CHECK(s.contexts[0].until == script::Until::Still && !s.message);
	at({false, false, true});  // no one: the wait is over, and the frame ends there
	PT_CHECK(s.contexts[0].until == script::Until::Frames && !s.message && !s.turnToPlayer);
	at({});
	// The next frame, 104 asks for the turn and 44 runs.
	PT_CHECK(s.turnToPlayer && s.message == (script::Message{7, 5}));
	PT_CHECK(s.message == (script::Message{7, 5}) && s.contexts.size() == 1);
	PT_CHECK(s.contexts[0].until == script::Until::MessageOut);
	at({false, true, false});  // a press while the text comes out does not end 44
	at({});
	PT_CHECK(s.contexts[0].until == script::Until::MessageOut);
	at({true, false, false});  // out: 49 runs and waits
	PT_CHECK(s.contexts[0].until == script::Until::Press && script::variable(s, 0x4000) == 0);
	at({true, false, false});
	at({});
	PT_CHECK(s.contexts.size() == 1 && script::variable(s, 0x4000) == 0);
	at({false, true, false});
	// 52 closes the box and does not wait: the script runs to its end in the same frame.
	PT_CHECK(s.contexts.empty() && script::variable(s, 0x4000) == 1 && script::variable(s, 0x4001) == 1);
	PT_CHECK(!s.message.has_value() && !s.held);
}

// A wait inside a call keeps the call: the return after it goes back to the caller.
void waitInCall() {
	Builder f(1);
	f.entry(0);
	f.op(cmd::call).to("sub");
	f.op(setNumber).u16(0x4001).u16(1);
	f.op(cmd::end);
	f.label("sub");
	f.op(waitFade);
	f.op(cmd::back);
	const Blob file = f.done();
	script::ScriptState s;
	PT_CHECK(script::start(s, one(file), {0, 0, 0}));
	for (int n = 0; n < 10 && !s.contexts.empty(); ++n) {
		PT_CHECK(script::step(s, script::Commands::engine(), one(file)));
	}
	PT_CHECK(s.contexts.empty() && script::variable(s, 0x4001) == 1);
}

// The same state and the same scripts give the same next state, byte for byte.
void deterministic() {
	Builder f(1);
	f.entry(0);
	f.op(setNumber).u16(0x4000).u16(3);
	f.op(cmd::call).to("sub");
	f.op(cmd::end);
	f.label("sub");
	f.op(add).u16(0x4000).u16(0x4000);
	f.op(cmd::back);
	const Blob file = f.done();
	script::ScriptState a, b;
	PT_CHECK(runAll(a, file) && runAll(b, file));
	PT_CHECK(script::save(a) == script::save(b));
	PT_CHECK(script::variable(a, 0x4000) == 6);
}

// Every entry of every command file, on a fresh state, until it ends or stops; which commands stop the most.
void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("script_test: PT_ROM not set, the player's ROM is not run\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image)
		return;
	// The badge mart's lists by badge count, and every list of 328 read (tools/harness/script_badgemart.py).
	{
		const auto &arm9 = image->header().arm9;
		PT_CHECK(std::size_t{arm9.romOffset} + arm9.size <= image->bytes().size());
		const rom::Bytes code = image->bytes().subspan(arm9.romOffset, arm9.size);
		const auto none = script::shopItems(code, arm9.ramAddress, script::Shop{true, 0}, 0);
		const auto all = script::shopItems(code, arm9.ramAddress, script::Shop{true, 0}, 0xFF);
		PT_CHECK(none == std::vector<std::uint16_t>({4, 17, 18, 22}) && all && all->size() == 19);
		for (std::uint16_t k = 0; k < formats::item::martListCount; ++k) {
			const auto items = script::shopItems(code, arm9.ramAddress, script::Shop{false, k}, 0);
			PT_CHECK(items && !items->empty());
		}
	}
	// 608's points (tools/harness/script_score.py): events 0, 23 and 26 give 1, 30 and 500.
	std::vector<std::uint16_t> points;
	{
		const auto &arm9 = image->header().arm9;
		auto read = script::scorePoints(image->bytes().subspan(arm9.romOffset, arm9.size));
		PT_CHECK(read && read->size() == script::kScoreEvents);
		if (read) {
			points = std::move(*read);
			PT_CHECK(points[0] == 1 && points[23] == 30 && points[26] == 500);
		}
	}
	// 485's caps (tools/harness/script_records.py): 999,999 for records 0x31 and 0x46, 999,999,999 for 0x3A and 1,
	// 9,999 for 0x73-0x75.
	std::vector<std::uint32_t> caps;
	{
		const auto &arm9 = image->header().arm9;
		auto read = script::recordCaps(image->bytes().subspan(arm9.romOffset, arm9.size));
		PT_CHECK(read && read->size() == script::kRecordCount);
		if (read) {
			caps = std::move(*read);
			PT_CHECK(caps[0x31] == 999'999 && caps[0x46] == 999'999 && caps[0x3A] == 999'999'999 && caps[1] == 999'999'999);
			PT_CHECK(caps[0x73] == 9'999 && caps[0x74] == 9'999 && caps[0x75] == 9'999);
		}
	}
	script::LookTables romLooks;
	// The looks (tools/harness/script_looks.py): trainer id 0 offers the boy looks 3, 5, 11 and 31 (classes 60, 6, 24
	// and 57); id 5 offers the girl looks 37, 13, 63 and 6 (classes 35, 36, 33 and 3).
	{
		const auto &arm9 = image->header().arm9;
		auto looks = script::readLooks(image->bytes().subspan(arm9.romOffset, arm9.size));
		PT_CHECK(looks.has_value());
		if (looks) {
			romLooks = *looks;
			const auto boy = script::offeredLooks(*looks, 0, 0), girl = script::offeredLooks(*looks, 5, 1);
			PT_CHECK(boy[0].id == 3 && boy[1].id == 5 && boy[2].id == 11 && boy[3].id == 31 && boy[0].trainerClass == 60 &&
					 boy[3].trainerClass == 57);
			PT_CHECK(girl[0].id == 37 && girl[1].id == 13 && girl[2].id == 63 && girl[3].id == 6 &&
					 girl[0].trainerClass == 35 && girl[3].trainerClass == 3);
		}
	}
	fs::Tree tree(*image);
	// The species each trade's trainer wants (trade.md, The records), for 550 and 552.
	std::vector<std::uint16_t> wanted;
	if (auto records = formats::trade::readRecords(tree); records) {
		for (const formats::trade::Record &record : *records) {
			wanted.push_back(record.wanted);
		}
	}
	PT_CHECK((wanted == std::vector<std::uint16_t>{66, 418, 308, 456}));
	auto archive = tree.archive("fielddata/script/scr_seq.narc");
	PT_CHECK(archive.has_value());
	if (!archive)
		return;
	auto trainers = tree.archive("poketool/trainer/trdata.narc");
	PT_CHECK(trainers.has_value());
	if (!trainers)
		return;
	// 233's answer: the word at +0x10 of the trainer's 20-byte record (docs/re/game-scripts.md).
	const script::TrainerKind kindOf = [&](std::uint16_t index) -> std::optional<std::uint32_t> {
		auto m = trainers->member(index);
		if (!m || !rom::fits(*m, 0x10, 4))
			return std::nullopt;
		return rom::le32(*m, 0x10);
	};
	// 230's answer: the trainer message tables (docs/re/game-scripts.md).
	auto offsets = tree.member("poketool/trmsg/trtblofs.narc", 0);
	auto pairs = tree.member("poketool/trmsg/trtbl.narc", 0);
	PT_CHECK(offsets.has_value() && pairs.has_value());
	if (!offsets || !pairs)
		return;
	const script::TrainerText lineOf = [&](std::uint16_t trainer, std::uint16_t kind) -> std::optional<std::uint16_t> {
		auto line = formats::trainerLine(*offsets, *pairs, trainer, kind);
		return line ? *line : std::nullopt;
	};
	// 73, 75 and 78's answer: the sound archive's player and length of each sound.
	auto soundData = tree.file("data/sound/pl_sound_data.sdat");
	PT_CHECK(soundData.has_value());
	if (!soundData)
		return;
	auto sounds = formats::sound::Archive::read(*soundData);
	PT_CHECK(sounds.has_value());
	if (!sounds)
		return;
	std::map<std::uint16_t, std::optional<script::SoundLength>> lengths;
	const script::SoundOf soundOf = [&](std::uint16_t n) -> rom::Result<std::optional<script::SoundLength>> {
		if (auto known = lengths.find(n); known != lengths.end())
			return known->second;
		std::optional<script::SoundLength> length;
		if (n < sounds->sequences().size() && sounds->sequences()[n]) {
			const auto &info = *sounds->sequences()[n];
			auto file = sounds->file(info.file);
			auto sequence = file ? formats::sound::readSequence(*file) : std::unexpected(file.error());
			auto updates = sequence ? formats::sound::updatesToEnd(*sequence) : std::unexpected(sequence.error());
			if (!updates)
				return std::unexpected(updates.error());
			length = script::SoundLength{info.player, *updates};
		}
		lengths.emplace(n, length);
		return length;
	};
	const script::SoundOf cryOf = [&](std::uint16_t species) -> rom::Result<std::optional<script::SoundLength>> {
		const auto &info = *sounds->sequences()[formats::sound::crySequence];
		auto file = sounds->file(info.file);
		auto sequence = file ? formats::sound::readSequence(*file) : std::unexpected(file.error());
		auto updates = sequence ? formats::sound::updatesToEnd(
									  *sequence, formats::sound::waveCycles(*sounds, formats::sound::cryBank(species)))
								: std::unexpected(sequence.error());
		if (!updates)
			return std::unexpected(updates.error());
		return script::SoundLength{info.player, *updates};
	};
	const script::ItemCount noItem = [](std::uint16_t, std::span<const script::ItemChange>)
		-> rom::Result<std::optional<std::uint16_t>> { return std::nullopt; };
	const script::ItemRoom room = [](std::uint16_t, std::uint16_t, std::span<const script::ItemChange>)
		-> rom::Result<bool> { return true; };
	const script::ItemPocket firstPocket = [](std::uint16_t) -> rom::Result<std::uint8_t> { return 0; };
	const script::FlagOf nobody = [](std::uint16_t) { return std::optional<std::uint16_t>{}; };
	const script::Files files = [&](std::uint16_t n) -> rom::Result<rom::Bytes> {
		auto m = archive->member(n);
		if (!m) {
			return std::unexpected(rom::Error{m.error().message});
		}
		return *m;
	};
	const auto commands = script::Commands::engine();
	// The lowest number that starts each common script, for 228; a zone's own entry e is started as e + 1.
	std::map<std::pair<std::uint16_t, std::uint16_t>, std::uint16_t> numbers;
	for (std::uint16_t n = 10999; n >= 2000; --n) {
		const auto ref = formats::resolveScript(n, 0, 0);
		numbers[{ref.file, ref.entry}] = n;
	}
	std::map<std::uint16_t, std::size_t> blocking;  // command -> scripts it stopped
	std::map<std::string, std::size_t> otherErrors;
	std::size_t scripts = 0, ended = 0, running = 0;
	// With PT_SCRIPT_STOPS naming a file, each entry's outcome goes there, a line each: file, entry, and "end",
	// "runs", "command N" or the error.
	const char *stopsPath = std::getenv("PT_SCRIPT_STOPS");
	std::FILE *stops = stopsPath ? std::fopen(stopsPath, "w") : nullptr;
	for (std::size_t i = 0; i < archive->size(); ++i) {
		auto m = archive->member(i);
		if (!m)
			continue;
		auto file = formats::readScriptFile(*m);
		if (!file)
			continue;  // a level script file, or empty
		for (std::size_t e = 0; e < file->entries.size(); ++e) {
			++scripts;
			script::ScriptState s;
			const auto common = numbers.find({static_cast<std::uint16_t>(i), static_cast<std::uint16_t>(e)});
			s.number = common != numbers.end() ? common->second : static_cast<std::uint16_t>(e + 1);
			PT_CHECK(script::start(s, files, {static_cast<std::uint16_t>(i), 0, static_cast<std::uint16_t>(e)}));
			script::Result<void> r;
			// The menus shown so far in this entry, by variable, bank and options: a menu shown again gets its last
			// option (most often the way out), so a script that brings its menu back after each choice ends.
			std::vector<script::Menu> menusShown;
			bool menuAnswered = false;
			// Every frame, as if:
			// - each message came out at once, A were pressed, no one were mid-step and no one present (685 gives 0);
			// - the party had no Pokémon (238 and 410 give 0, 408 finds no member);
			// - the Pokédex had seen nothing (286 gives 0);
			// - the player stood on tile (0, 0) of zone 0, faced down, had no badge and no money;
			// - no record of save section 14 was in use, in either group;
			// - the bag was empty with room for anything, every item going in pocket 0;
			// - the clock showed Monday 1 January 2024, 12 o'clock;
			// - the zone's place was 0, and everyone had ground;
			// - none of 702's saved counts held, and the field generator was at 0;
			// - a save existed, and each save asked for ended at once, not written;
			// - a door stood wherever 360 looked;
			// - the trades' records and the records' caps were the ROM's;
			// - save section 12 was a new game's (an empty store, a count of 0).
			script::Input every{true, true, true, [](std::uint16_t) { return std::optional<std::uint16_t>{}; },
									  kindOf, 0, 0, lineOf, script::pad::a,
									  std::array<std::uint16_t, 2>{0, 0}, 0, 0, 0, soundOf, cryOf, noItem, room, nobody, firstPocket,
									  std::array<std::uint8_t, 4>{1, 1, 1, 24}, 0, 1, false, 0, 0, 12, 0, false, 0, 3,
									  [](std::uint16_t, std::uint16_t) { return std::optional<std::uint16_t>{66}; },
									  std::vector<std::uint16_t>{}, 0,
									  std::vector<std::array<std::uint16_t, 4>>{}, points,
									  romLooks.looks[0], script::offeredLooks(romLooks, 0, 0), wanted, std::nullopt,
									  true, 0};
			every.recordCaps = caps;
			every.seen = 0;
			every.money = 0;
			every.usedPhotos = 0;
			every.waterSwitch = 0;
			every.eggWaiting = false;
			every.filledBoxSlots = 0;
			every.extraSaveMade = false;
			every.partyEventSlots = 0;
			every.partyBadSlots = 0;
			every.sailProps = 0xFF;  // each trip's prop near the player
			every.unownSeen = 0;
			every.hallSpecies = 0;
			every.transferFull = false;
			every.playerAt = std::array<std::uint16_t, 2>{0, 0};
			every.playerGridHeight = 0;
			every.mysteryGift = script::MysteryGift{};
			every.partyHeldItems = std::vector<std::uint16_t>{};
			every.talkerKind = 0;
			every.eggReady = true;
			every.mapBlockBits = 0;
			every.frontierByte = 0;
			every.towerBest = 0;
			every.frontierMarks = 0;
			every.clockSeconds = 820584411;  // 2026-01-01 12:06:51, the harness's clock
			for (int frame = 0; frame < 64 && r && !s.contexts.empty(); ++frame) {
				r = script::step(s, commands, files, every);
				if (s.menu && s.menu->shown && !s.menu->options.empty()) {
					if (!menuAnswered) {
						menuAnswered = true;
						const auto same = [&](const script::Menu &seen) {
							return seen.variable == s.menu->variable && seen.bank == s.menu->bank && seen.options == s.menu->options;
						};
						if (std::ranges::any_of(menusShown, same)) {
							s.menu->cursor = static_cast<std::uint8_t>(s.menu->options.size() - 1);
						} else {
							menusShown.push_back(*s.menu);
						}
					}
				} else {
					menuAnswered = false;
				}
				// No field here: every movement 94 gives ends at once.
				s.moving = static_cast<std::uint8_t>(s.moving - s.moves.size());
				s.moves.clear();
				// No time here: each count down (3) is at its last frame.
				for (const script::Context &c : s.contexts) {
					if (c.until == script::Until::Count) {
						PT_CHECK(script::setVariable(s, c.answer, 1));
					}
				}
				// Nor a healing machine: its animation (571) is over at once.
				if (s.healMachine) {
					s.healMachine.reset();
					for (script::Context &c : s.contexts) {
						c.wait = 0;
					}
				}
				// No time here: each sound and volume fade is over at once.
				s.playing.fill(0);
				s.musicVolume.left = 0;
				s.saveAsked = false;
				s.extraSaveAsked = false;  // the extra save data is made at once
				s.tramRide.reset();  // and each tram ride
				s.sail.reset();  // and each trip of 573
				// No screen here: each fade is over at once.
				if (s.fade) {
					s.fade->elapsed = script::fadeFrames(*s.fade);
				}
				// No shops here: each one is closed at once; no field: each warp is made at once.
				s.shop.reset();
				s.goodsShop.reset();
				s.recordsScreen.reset();
				s.frontierRecord.reset();
				s.towerRecord.reset();
				s.screen.reset();
				s.warpTo.reset();
				// No party here: each Pokémon given (150) is taken at once.
				if (s.gift) {
					PT_CHECK(script::giftTaken(s, true).has_value());
				}
				// No map here: each restart (161) is over at once.
				for (script::Context &c : s.contexts) {
					if (c.until == script::Until::Field) {
						c.wait = 0;
					}
				}
				// No starter screen here: the first starter is picked at once.
				if (s.starterScreen) {
					PT_CHECK(script::chooseStarter(s, 0).has_value());
				}
				// No party screen here: it is left with no member picked. A trade asked for is made and over at once.
				if (s.partyScreen) {
					PT_CHECK(script::choosePartyMember(s, std::nullopt).has_value());
				}
				// No naming screen here: the name is kept.
				if (s.naming && !s.naming->closed) {
					PT_CHECK(script::nameChosen(s, false).has_value());
				}
				if (s.tradeDemo) {
					PT_CHECK(script::tradeMade(s, 0, 0, {}, {}).has_value());
					s.tradeDemo.reset();
				}
				// No field here: each gym turn is shown at once.
				s.gymTurn.reset();
				// No battles here: each one asked for is won at once.
				if (s.battle) {
					s.battle.reset();
					s.battleResult = 1;
				}
			}
			if (stops) {
				std::fprintf(stops, "%zu %zu %s\n", i, e,
							 r ? (s.contexts.empty() ? "end" : "runs")
							   : (r.error().unknown ? std::format("command {}", r.error().command)
												   : r.error().message).c_str());
			}
			if (r && !s.contexts.empty()) {
				++running;
			} else if (r) {
				++ended;
			} else if (!r && r.error().unknown) {
				++blocking[r.error().command];
			} else if (!r) {
				// Keep the kind of error, not where it happened.
				const auto &msg = r.error().message;
				const auto colon = msg.rfind(": ");
				++otherErrors[colon == std::string::npos ? msg : msg.substr(colon + 2)];
			}
		}
	}
	if (stops) {
		std::fclose(stops);
	}
	std::vector<std::pair<std::size_t, std::uint16_t>> order;
	for (const auto &[command, n] : blocking)
		order.emplace_back(n, command);
	std::ranges::sort(order, [](const auto &a, const auto &b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });

	std::size_t blocked = 0;
	for (const auto &[n, command] : order)
		blocked += n;
	std::size_t others = 0;
	for (const auto &[what, n] : otherErrors)
		others += n;
	PT_CHECK(scripts > 0 && ended + blocked + others + running == scripts);
	std::printf("script_test: player's ROM: %zu scripts, %zu end, %zu stop on an unknown command (%zu commands), "
				"%zu stop on another error, %zu still run after 64 frames\n",
				scripts, ended, blocked, order.size(), others, running);
	std::printf("script_test: commands that stop the most scripts:");
	for (std::size_t k = 0; k < order.size() && k < 25; ++k)
		std::printf(" %u (%zu)", order[k].second, order[k].first);
	std::printf("\n");
	for (const auto &[what, n] : otherErrors)
		std::printf("script_test: %zu stop with: %s\n", n, what.c_str());

	// Home's white-out script (0x7E4; game-scripts.md, Home's white-out script), each message out at once, A pressed
	// every frame and each movement over at once: the game's commands in the game's order, and 79 lets the script go
	// on within 2 frames of the game's 150 after 78: the sound clock's phase moves it by one, and the game sees the
	// jingle end on even frames only (O54).
	script::Commands traced = commands;
	std::vector<std::pair<int, std::uint16_t>> ran;
	int frame = 0;
	for (const std::uint16_t id : commands.known()) {
		traced.set(id, [&, meaning = *commands.find(id)](script::Machine &m) {
			ran.emplace_back(frame, m.command());
			return meaning(m);
		});
	}
	script::ScriptState home;
	home.number = 0x7E4;
	const script::Input atHome{true, true, true, {}, kindOf, 0, 0, lineOf, script::pad::a, std::nullopt, 0, 1, 414,
							   soundOf, cryOf};
	PT_CHECK(script::start(home, files, formats::resolveScript(0x7E4, 0, 0)));
	script::Result<void> r = {};
	for (; frame < 600 && r && !home.contexts.empty(); ++frame) {
		r = script::step(home, traced, files, atHome);
		home.moving = static_cast<std::uint8_t>(home.moving - home.moves.size());
		home.moves.clear();
	}
	std::vector<std::uint16_t> homeOrder;
	std::map<std::uint16_t, int> first;
	for (const auto &[f, c] : ran) {
		homeOrder.push_back(c);
		first.emplace(c, f);
	}
	const std::vector<std::uint16_t> game{96, 94, 94, 95, 188, 189, 205, 44, 188, 189, 52, 78, 79, 334, 188, 189,
										  32, 29, 32, 29, 44, 27, 49, 52, 97, 2};
	PT_CHECK(r && home.contexts.empty() && home.heal && homeOrder == game);
	PT_CHECK(first.contains(334) && first.contains(78) && std::abs(first[334] - first[78] - 150) <= 2);
	std::printf("script_test: home's white-out script: %zu commands%s, 334 %d frames after 78\n", homeOrder.size(),
				homeOrder == game ? " as the game runs them" : ", not the game's", first[334] - first[78]);
}

}  // namespace

// 94 hands its list to whoever moves the objects and counts it running; 95 waits until the count is back to 0. The
// list is read from the offset after the command; actions without a measured meaning and special objects stop.
void movements() {
	// The walk families as tools/harness/script_movement.py measured them: 4-7 64 frames a tile, down to 20-23 4.
	for (std::uint16_t code = 4; code < 24; ++code) {
		const auto a = script::action(code);
		const std::uint16_t want[] = {64, 32, 16, 8, 4};
		PT_CHECK(a && a->act == script::Act::Walk && a->direction == (code & 3) && a->tiles == 1 &&
				 a->frames == want[(code - 4) / 4]);
	}
	PT_CHECK(!script::action(24));
	for (const auto &[code, frames] : {std::pair{60, 4}, {64, 32}, {67, 40}, {68, 40}, {70, 2}, {74, 2}}) {
		const auto a = script::action(static_cast<std::uint16_t>(code));
		PT_CHECK(a && a->act == script::Act::Wait && a->frames == frames);
	}
	PT_CHECK(script::action(71) && script::action(71)->act == script::Act::LockFacing && script::action(71)->frames == 2);
	PT_CHECK(script::action(72) && script::action(72)->act == script::Act::FreeFacing && script::action(72)->frames == 2);
	const auto build = [](std::uint16_t who, std::uint16_t action) {
		Builder f(1);
		f.entry(0);
		f.op(move).u16(who).to("list");
		f.op(waitMoves);
		f.op(setNumber).u16(0x4000).u16(1);
		f.op(cmd::end);
		f.label("list");
		f.u16(12).u16(2).u16(action).u16(1).u16(script::kMovementEnd).u16(0);
		return f.done();
	};
	{
		const Blob file = build(0x8004, 1);
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 3));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, script::Commands::engine(), one(file)));
		const std::vector<script::MoveRequest> want = {{3, {{12, 2}, {1, 1}}}};
		PT_CHECK(s.moves == want && s.moving == 1);
		s.moves.clear();
		for (int frame = 0; frame < 3; ++frame) {
			PT_CHECK(script::step(s, script::Commands::engine(), one(file)));
		}
		PT_CHECK(*script::variable(s, 0x4000) == 0 && s.contexts.size() == 1);
		// The script goes on 3 frames after the count is back to 0 (tools/harness/script_waitframes.py).
		s.moving = 0;
		for (int frame = 1; frame < 3; ++frame) {
			PT_CHECK(script::step(s, script::Commands::engine(), one(file)));
			PT_CHECK(*script::variable(s, 0x4000) == 0);
		}
		PT_CHECK(script::step(s, script::Commands::engine(), one(file)));
		PT_CHECK(*script::variable(s, 0x4000) == 1 && s.contexts.empty());
	}
	for (const auto &[who, action, says] : {std::tuple{std::uint16_t{0}, std::uint16_t{24}, "action 24"},
											std::tuple{std::uint16_t{0xF1}, std::uint16_t{1}, "no stand-in"}}) {
		const Blob file = build(who, action);
		script::ScriptState s;
		auto r = runAll(s, file);
		PT_CHECK(!r && r.error().command == move && r.error().message.contains(says));
		PT_CHECK(s.moves.empty() && s.moving == 0);
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(move).u16(0).to("list");
		f.op(cmd::end);
		f.label("list");
		f.u16(12).u16(1);  // no end
		const Blob file = f.done();
		script::ScriptState s;
		auto r = runAll(s, file);
		PT_CHECK(!r && r.error().message.contains("past the file"));
	}
}

// 73 starts its sound on the sound's player, and 75 waits until that player is quiet: the clock gives 174,592 cycles
// an update against 560,190 a frame, and a sound plays from 2 updates after its frame. 75 goes on 2 steps after the
// step its player goes quiet, or 3 after it on a quiet player; 78 starts a jingle on player 2 with a countdown of 15,
// and 79 waits as 75 does on player 2, then 2 steps for each count (docs/re/sound.md, Length).
// 123-126 ask the bag (game-scripts.md, Commands 123 and 124, Commands 125 and 126): 123 gives n when they fit and
// 124 takes n when the first slot holds them, each as a change the bag's answers see at once; 125 tests room and 126
// at least n in the first slot; item and n may be variables; none waits.
void bagTests() {
	const auto commands = script::Commands::engine();
	const auto build = [](std::vector<std::array<std::uint16_t, 3>> asks) {
		Builder f(1);
		f.entry(0);
		std::uint16_t into = 0x8000;
		for (const auto &[command, item, n] : asks) {
			f.op(command).u16(item).u16(n).u16(into++);
		}
		f.op(cmd::end);
		return f.done();
	};
	// 5 of item 17 in the bag, with pending changes on top; room for up to 7 of anything; item 9 has no pocket.
	const auto held = [](std::uint16_t item, std::span<const script::ItemChange> pending) {
		std::int32_t n = item == 17 ? 5 : 0;
		for (const script::ItemChange &c : pending) {
			n += c.item == item ? (c.take ? -c.n : c.n) : 0;
		}
		return n;
	};
	script::Input bag;
	bag.itemCount = [&](std::uint16_t item,
						std::span<const script::ItemChange> pending) -> rom::Result<std::optional<std::uint16_t>> {
		if (item == 9) {
			return std::unexpected(rom::Error{"item 9 has no pocket"});
		}
		const auto n = held(item, pending);
		return n > 0 ? std::optional<std::uint16_t>{static_cast<std::uint16_t>(n)} : std::nullopt;
	};
	bag.itemRoom = [&](std::uint16_t item, std::uint16_t n,
					   std::span<const script::ItemChange> pending) -> rom::Result<bool> {
		if (item == 9) {
			return std::unexpected(rom::Error{"item 9 has no pocket"});
		}
		return held(item, pending) + n <= 7;
	};
	// The variables 0x8000 on get each answer in turn; none if the script does not end in its first step.
	const auto answers = [&](std::vector<std::array<std::uint16_t, 3>> asks, const script::Input &input,
							 std::vector<script::ItemChange> *changes = nullptr) -> std::optional<std::vector<std::uint16_t>> {
		const Blob file = build(asks);
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x4010, 17) && script::setVariable(s, 0x4011, 6));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		if (!script::step(s, commands, one(file), input) || !s.contexts.empty()) {
			return std::nullopt;
		}
		if (changes) {
			*changes = s.items;
		}
		std::vector<std::uint16_t> got;
		for (std::size_t k = 0; k < asks.size(); ++k) {
			got.push_back(*script::variable(s, static_cast<std::uint16_t>(0x8000 + k)));
		}
		return got;
	};
	using Got = std::optional<std::vector<std::uint16_t>>;
	PT_CHECK((answers({{bagHas, 17, 5}, {bagHas, 17, 6}, {bagHas, 18, 0}, {bagHas, 0x4010, 0x4011}}, bag) ==
			  Got{{1, 0, 0, 0}}));
	PT_CHECK((answers({{bagRoom, 17, 2}, {bagRoom, 17, 3}, {bagRoom, 0x4010, 0x4011}}, bag) == Got{{1, 0, 0}}));
	std::vector<script::ItemChange> changes;
	PT_CHECK((answers({{giveItem, 17, 2}, {giveItem, 17, 1}, {bagHas, 17, 7}, {takeItem, 17, 8}, {takeItem, 17, 7},
					   {bagHas, 17, 1}, {takeItem, 18, 0}},
					  bag, &changes) == Got{{1, 0, 1, 0, 1, 0, 0}}));
	PT_CHECK((changes == std::vector<script::ItemChange>{{17, 2, false}, {17, 7, true}}));
	for (const std::uint16_t command : {giveItem, takeItem, bagRoom, bagHas}) {
		PT_CHECK(!answers({{command, 9, 1}}, bag) && !answers({{command, 17, 1}}, {}));
	}
	// 127 and 128 take an item and a variable.
	const auto single = [&](std::uint16_t command, std::uint16_t item, const script::Input &input) -> std::optional<std::uint32_t> {
		Builder f(1);
		f.entry(0);
		f.op(command).u16(item).u16(0x8000);
		f.op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x4010, 17));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		if (!script::step(s, commands, one(file), input) || !s.contexts.empty()) {
			return std::nullopt;
		}
		return *script::variable(s, 0x8000);
	};
	script::Input items;
	items.itemPocket = [](std::uint16_t item) -> rom::Result<std::uint8_t> {
		if (item == 9) {
			return std::unexpected(rom::Error{"no item 9"});
		}
		return static_cast<std::uint8_t>(item == 17 ? 1 : 3);
	};
	PT_CHECK(single(itemPocket, 17, items) == 1u && single(itemPocket, 0x4010, items) == 1u && single(itemPocket, 328, items) == 3u);
	PT_CHECK(!single(itemPocket, 9, items) && !single(itemPocket, 17, {}));
	// 101: the person with the id has their flag set and is asked to go; no one with the id, nothing.
	script::Input people;
	people.flagOf = [](std::uint16_t id) { return id == 3 ? std::optional<std::uint16_t>{1000} : std::nullopt; };
	for (const std::uint16_t who : {std::uint16_t{3}, std::uint16_t{0x4010}, std::uint16_t{5}}) {
		Builder f(1);
		f.entry(0);
		f.op(removePerson).u16(who);
		f.op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x4010, 3) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), people) && s.contexts.empty());
		const bool there = who != 5;
		PT_CHECK(script::flag(s, 1000) == there && s.removed == (there ? std::vector<std::uint16_t>{3} : std::vector<std::uint16_t>{}));
		script::ScriptState blind;
		PT_CHECK(script::start(blind, one(file), {0, 0, 0}) && !script::step(blind, commands, one(file), {}));
	}
	// 180 waits until the starter screen closes; 181 writes the pick to 0x4030 and goes on
	// (tools/harness/script_starter.py). 181 with no pick, a pick with no screen and a fourth cursor fail.
	{
		Builder f(1);
		f.entry(0);
		f.op(openStarters).op(takeStarter).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(!script::chooseStarter(s, 0));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		PT_CHECK(s.starterScreen && !s.starterPick && s.contexts.size() == 1);
		PT_CHECK(script::step(s, commands, one(file)) && s.starterScreen && s.contexts.size() == 1);
		PT_CHECK(script::load(script::save(s)) == s);
		PT_CHECK(!script::chooseStarter(s, 3) && s.starterScreen);
		PT_CHECK(script::chooseStarter(s, 1) && !s.starterScreen && s.starterPick == 390);
		PT_CHECK(script::load(script::save(s)) == s);
		PT_CHECK(script::step(s, commands, one(file)) && s.contexts.empty());
		PT_CHECK(script::variable(s, 0x4030) == 390 && script::variable(s, 0x4000) == 1 && !s.starterPick);
		Builder g(1);
		g.entry(0);
		g.op(takeStarter).op(cmd::end);
		script::ScriptState t;
		PT_CHECK(!runAll(t, g.done()));
	}
	// 150 asks for a Pokémon (species from a variable, level, item) and holds the script giftFrames; then whoever keeps
	// the party answers, and the variable gets 1 if it was added, 0 if the party was full (tools/harness/script_gift.py).
	for (const bool added : {true, false}) {
		Builder f(1);
		f.entry(0);
		f.op(givePokemon).u16(0x8000).u16(5).u16(0).u16(0x800C).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8000, 387) && script::setVariable(s, 0x800C, 7));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		PT_CHECK((s.gift == script::Gift{387, 5, 0}) && s.contexts.size() == 1);
		PT_CHECK(script::load(script::save(s)) == s);
		PT_CHECK(script::giftTaken(s, added).has_value() && !s.gift);
		int steps = 0;
		while (steps < 10 && !s.contexts.empty()) {
			PT_CHECK(script::step(s, commands, one(file)));
			++steps;
		}
		PT_CHECK(steps == script::kGiftFrames && script::variable(s, 0x800C) == (added ? 1 : 0));
		PT_CHECK(!script::giftTaken(s, true));
	}
	// 151 asks for an egg (species and place, values) and holds the script giftFrames, then until whoever keeps the
	// party takes it; with six in the party it asks nothing and goes on (tools/harness/script_egg.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(giveEgg).u16(0x8004).u16(11).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387, 0};
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 175));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK((s.gift == script::Gift{175, 0, 0, 2011}) && s.contexts.size() == 1);
		PT_CHECK(script::load(script::save(s)) == s);
		int steps = 1;
		while (steps < 10 && !s.contexts.empty()) {
			PT_CHECK(script::step(s, commands, one(file), in));
			++steps;
		}
		PT_CHECK(steps == 10 && !s.contexts.empty());  // held until the egg is taken
		PT_CHECK(script::giftTaken(s, true).has_value());
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty());

		script::ScriptState full;
		in.partySpecies = std::vector<std::uint16_t>(6, 387);
		PT_CHECK(script::setVariable(full, 0x8004, 175));
		PT_CHECK(script::start(full, one(file), {0, 0, 0}) && script::step(full, commands, one(file), in));
		PT_CHECK(!full.gift && full.contexts.empty());

		script::ScriptState unknown;
		PT_CHECK(script::start(unknown, one(file), {0, 0, 0}) && !script::step(unknown, commands, one(file)));
	}
	// 187 opens the naming screen for a party member (a value) and holds until it closes; its variable then gets 0 for a
	// name written or 1 for one kept, and the next command runs kNameWrittenFrames or kNameKeptFrames after the frame
	// that closed it (tools/harness/script_naming.py). A slot past the party is refused.
	for (const bool written : {true, false}) {
		Builder f(1);
		f.entry(0);
		f.op(nameMember).u16(0x8005).u16(0x800C).op(cmd::end);
		const Blob file = f.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387, 175};
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8005, 1) && script::setVariable(s, 0x800C, 7));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK((s.naming == script::Naming{1, false, false}) && s.contexts.size() == 1);
		script::ScriptState none;
		PT_CHECK(!script::nameChosen(none, true));
		for (int i = 0; i < 20; ++i) {
			PT_CHECK(script::step(s, commands, one(file), in));
		}
		PT_CHECK(s.naming && s.contexts.size() == 1 && script::variable(s, 0x800C) == 7);
		PT_CHECK(script::nameChosen(s, written).has_value() && !script::nameChosen(s, written));
		PT_CHECK(script::load(script::save(s)) == s);
		int frames = 0;
		while (frames < 400 && !s.contexts.empty()) {
			PT_CHECK(script::step(s, commands, one(file), in));
			++frames;
		}
		PT_CHECK(frames == (written ? script::kNameWrittenFrames : script::kNameKeptFrames) && !s.naming);
		PT_CHECK(script::variable(s, 0x800C) == (written ? script::kNameWritten : script::kNameKept));

		script::ScriptState past;
		PT_CHECK(script::setVariable(past, 0x8005, 2) && script::start(past, one(file), {0, 0, 0}));
		PT_CHECK(!script::step(past, commands, one(file), in));
	}
	// 293 asks for a battle with one trainer (a value) and waits for it; 236 then reads the result
	// (tools/harness/script_rivalbattle.py).
	for (const std::uint32_t result : {std::uint32_t{1}, std::uint32_t{2}}) {
		Builder f(1);
		f.entry(0);
		f.op(rivalBattle).u16(0x8004).op(notLost).u16(0x800C).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 851) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file)) && s.contexts.size() == 1);
		PT_CHECK((s.battle == script::BattleRequest{851, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file)) && s.contexts.size() == 1);
		s.battle.reset();
		s.battleResult = result;
		PT_CHECK(script::step(s, commands, one(file)) && s.contexts.empty());
		PT_CHECK(script::variable(s, 0x800C) == (result == 1 ? 1 : 0));
	}
	// 222 copies 0x4030 into its variable (tools/harness/script_starterread.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(readStarter).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, script::kStarterVariable, 390) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file)) && s.contexts.empty() && script::variable(s, 0x8004) == 390);
	}
	// 98 and 99 ask the field to pause and let go a person's own movement, by id as written, and go on
	// (tools/harness/script_pause.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(pauseMovement).u16(2).op(resumeMovement).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)) && s.contexts.empty());
		PT_CHECK((s.pauses == std::vector<script::PauseSet>{{2, true}, {0x8004, false}}));
		PT_CHECK(script::load(script::save(s)) == s);
	}
	// 776 asks for 0xF1's stand-in on a tile (values), 94 may then move 0xF1, and 777 deletes it; 94 on 0xF1 or 777
	// with no stand-in stops the script (tools/harness/script_standin.py).
	{
		const auto ran = [&](auto &&ops) {
			Builder f(1);
			f.entry(0);
			f.op(setNumber).u16(0x8004).u16(4);
			ops(f);
			f.op(cmd::end);
			f.label("list");
			f.u16(14).u16(1).u16(0xFE).u16(0);
			const Blob file = f.done();
			script::ScriptState s;
			const bool ok = script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)).has_value();
			return std::pair{ok, s};
		};
		auto [made, s] = ran([](Builder &f) { f.op(makeStandIn).u16(0x8004).u16(9).op(dropStandIn).op(makeStandIn).u16(5).u16(6); });
		PT_CHECK(made && s.standIn && (s.standIns == std::vector<script::StandInChange>{{true, 4, 9}, {}, {true, 5, 6}}));
		PT_CHECK(script::load(script::save(s)) == s);
		PT_CHECK(!ran([](Builder &f) { f.op(dropStandIn); }).first);
		PT_CHECK(!ran([](Builder &f) { f.op(move).u16(0xF1).to("list"); }).first);
		PT_CHECK(ran([](Builder &f) { f.op(makeStandIn).u16(1).u16(1).op(move).u16(0xF1).to("list"); }).first);
		// 102 makes it with the camera on it, and 103 deletes it as 777 does (tools/harness/script_camera.py).
		auto [focused, c] = ran([](Builder &f) { f.op(makeFocus).u16(0x8004).u16(9).op(dropFocus).op(makeFocus).u16(5).u16(6); });
		PT_CHECK(focused && c.standIn &&
				 (c.standIns == std::vector<script::StandInChange>{{true, 4, 9, true}, {}, {true, 5, 6, true}}));
		PT_CHECK(script::load(script::save(c)) == c);
		PT_CHECK(!ran([](Builder &f) { f.op(dropFocus); }).first);
		PT_CHECK(ran([](Builder &f) { f.op(makeStandIn).u16(1).u16(1).op(dropFocus); }).first);
		// 817 asks the field to raise people 0x20 and 2; 818 changes nothing the engine keeps
		// (tools/harness/script_raise.py).
		auto [raised, rs] = ran([](Builder &f) { f.op(raisePeople); });
		PT_CHECK(raised && rs.raise && script::load(script::save(rs)) == rs);
	}
	// 220 puts the rival's starter's name in its buffer: 390 after 387, 393 after 390, 387 after anything else
	// (tools/harness/script_rivalstarter.py).
	for (const auto &[picked, rival] : {std::pair{387, 390}, {390, 393}, {393, 387}, {5, 387}}) {
		Builder f(1);
		f.entry(0);
		f.op(bufferRivalStarter).u8(2).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, script::kStarterVariable, static_cast<std::uint16_t>(picked)));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)) && s.contexts.empty());
		PT_CHECK(s.buffers[2] == script::Text::SpeciesName && s.bufferValues[2] == rival);
		PT_CHECK(script::load(script::save(s)) == s);
	}
	// 207 puts the other character's name in its buffer: bank 553's entry 1 for a boy, 0 for a girl
	// (tools/harness/script_othername.py); a buffer past those kept fails.
	for (const std::uint8_t gender : {std::uint8_t{0}, std::uint8_t{1}}) {
		Builder f(1);
		f.entry(0);
		f.op(bufferOtherName).u8(2).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		s.gender = gender;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)) && s.contexts.empty());
		PT_CHECK(s.buffers[2] == script::Text::OtherName && s.bufferValues[2] == (gender == 0 ? 1 : 0));
		PT_CHECK(script::load(script::save(s)) == s);
		Builder g(1);
		g.entry(0);
		g.op(bufferOtherName).u8(script::bufferCount).op(cmd::end);
		script::ScriptState t;
		PT_CHECK(!runAll(t, g.done()));
	}
	// 161 holds its script fieldRestartFrames (tools/harness/script_maprestart.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(restartField).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		int steps = 0;
		while (steps < 100 && !s.contexts.empty()) {
			PT_CHECK(script::step(s, commands, one(file)));
			++steps;
			if (steps == 1)
				PT_CHECK(script::load(script::save(s)) == s);
		}
		PT_CHECK(steps == script::kFieldRestartFrames + 1 && script::variable(s, 0x4000) == 1);
	}
	// 504 closes the field map and holds its script 7 frames, 2 with the map closed already; 161 starts it again
	// (tools/harness/script_mapclose.py).
	{
		const auto closing = [&](std::vector<std::uint16_t> ops) {
			Builder f(1);
			f.entry(0);
			for (const std::uint16_t op : ops) {
				f.op(op);
			}
			f.op(setNumber).u16(0x4000).u16(1).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState cs;
			PT_CHECK(script::start(cs, one(file), {0, 0, 0}));
			int steps = 0;
			while (steps < 100 && !cs.contexts.empty()) {
				PT_CHECK(script::step(cs, commands, one(file)));
				PT_CHECK(script::load(script::save(cs)) == cs);
				++steps;
			}
			return std::pair{steps, cs.fieldClosed};
		};
		using script::kFieldCloseFrames, script::kFieldClosedFrames, script::kFieldRestartFrames;
		PT_CHECK((closing({closeField}) == std::pair{kFieldCloseFrames + 1, true}));
		PT_CHECK((closing({closeField, restartField}) == std::pair{kFieldCloseFrames + kFieldRestartFrames + 1, false}));
		PT_CHECK((closing({closeField, closeField}) == std::pair{kFieldCloseFrames + kFieldClosedFrames + 1, true}));
	}
	// 337 blanks the screens and goes on; a fade (188) shows them again (tools/harness/script_blank.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(blankScreens).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file)));
		PT_CHECK(s.screensBlank && s.contexts.empty() && script::variable(s, 0x4000) == 1);
		PT_CHECK(script::load(script::save(s)) == s);
		Builder g(1);
		g.entry(0);
		g.op(startFade).u16(6).u16(1).u16(1).u16(0).op(cmd::end);
		const Blob faded = g.done();
		PT_CHECK(script::start(s, one(faded), {0, 0, 0}) && script::step(s, commands, one(faded)) && !s.screensBlank);
	}
	// 109: the person with the id (a value) is given the code as written; no one with the id, or the player, fails.
	script::Input moving;
	moving.movementOf = [](std::uint16_t id) { return id == 2 ? std::optional<std::uint16_t>{0} : std::nullopt; };
	for (const std::uint16_t who : {std::uint16_t{2}, std::uint16_t{0x4010}, std::uint16_t{5}, std::uint16_t{255}}) {
		Builder f(1);
		f.entry(0);
		f.op(setMovement).u16(who).u16(0x4011);
		f.op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x4010, 2) && script::setVariable(s, 0x4011, 48));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		const bool there = who == 2 || who == 0x4010;
		PT_CHECK(script::step(s, commands, one(file), moving).has_value() == there);
		PT_CHECK(s.movementSets == (there ? std::vector<script::MovementSet>{{2, 0x4011}} : std::vector<script::MovementSet>{}));
		script::ScriptState blind;
		PT_CHECK(script::start(blind, one(file), {0, 0, 0}) && !script::step(blind, commands, one(file), {}));
	}
	// 461: without 460 nothing is written; after it, the list as tools/harness/script_journal.py saw it, one 461 a step
	// (460 goes on in the same step).
	{
		Builder n(1);
		n.entry(0);
		n.op(addJournal).u16(16).u16(0).u16(0).u16(0).u16(0).op(cmd::end);
		script::ScriptState none;
		PT_CHECK(runAll(none, n.done()) && none.journal == (std::array<std::uint32_t, 4>{}));
		Builder f(1);
		f.entry(0);
		f.op(giveJournal);
		const std::vector<std::array<std::uint16_t, 5>> chain{{16, 0, 0, 0, 0}, {16, 0, 0, 0, 0}, {19, 5, 0, 0, 0},
															  {19, 6, 0, 0, 0}, {18, 7, 0, 0, 0}, {36, 0, 0, 0, 0},
															  {20, 0, 0, 0, 0}, {30, 0, 0, 0, 0}, {17, 0, 1, 2, 3}};
		for (const auto &c : chain) {
			f.op(addJournal).u16(c[0]).u16(c[1]).u16(c[2]).u16(c[3]).u16(c[4]);
		}
		f.op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		using List = std::array<std::uint32_t, 4>;
		const std::uint32_t a = 0x10, b = 0x50013, c = 0x60013, d = 0x70012, e = 0x24;
		const std::vector<List> want{{a, 0, 0, 0}, {a, 0, 0, 0}, {a, b, 0, 0}, {a, b, c, 0}, {a, b, c, d},
									 {b, c, d, e}, {b, c, d, e}, {b, c, d, e}, {c, d, e, 0x11}};
		std::vector<List> got;
		for (std::size_t k = 0; k < chain.size(); ++k) {
			PT_CHECK(script::step(s, commands, one(file), {}));
			got.push_back(s.journal);
		}
		PT_CHECK(got == want && !s.contexts.empty() && *script::flag(s, script::kJournalFlag));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty());
	}
	// 48 and 49: A or B ends the wait, in the step it comes; X does not (tools/harness/script_keywait.py).
	for (const std::uint16_t c : {waitKey, waitPress}) {
		for (const auto &[keys, ends] : {std::pair{script::pad::a, true}, {script::pad::b, true}, {script::pad::x, false},
										 {script::pad::up, false}}) {
			Builder f(1);
			f.entry(0);
			f.op(c).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
			PT_CHECK(s.contexts.size() == 1 && s.contexts[0].until == script::Until::Press);
			script::Input in;
			in.pressed = keys;
			in.press = keys == script::pad::a;
			PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty() == ends);
			PT_CHECK(script::variable(s, 0x4000) == (ends ? 1 : 0));
		}
	}
	// 50: as 48, but a direction ends it too; X does not (tools/harness/script_keywait_any.py).
	for (const auto &[keys, ends] : {std::pair{script::pad::a, true}, {script::pad::b, true}, {script::pad::up, true},
									 {script::pad::down, true}, {script::pad::left, true}, {script::pad::right, true},
									 {script::pad::x, false}}) {
		Builder f(1);
		f.entry(0);
		f.op(waitKeyOrWay).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
		PT_CHECK(s.contexts.size() == 1 && s.contexts[0].until == script::Until::PressOrWay);
		PT_CHECK(script::load(script::save(s)) == s);
		script::Input in;
		in.pressed = keys;
		in.press = keys == script::pad::a;
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty() == ends);
		PT_CHECK(script::variable(s, 0x4000) == (ends ? 1 : 0));
	}
	// 34: the cases tools/harness/script_flagvar.py ran; a number in the variable's place fails.
	for (const std::uint16_t n : {std::uint16_t{1000}, std::uint16_t{0x4001}, std::uint16_t{0}}) {
		Builder f(1);
		f.entry(0);
		f.op(setFlagNamed).u16(0x8005).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8005, n) && script::start(s, one(file), {0, 0, 0}));
		const auto flags = s.flags;
		const auto temporary = s.temporaryFlags;
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty());
		PT_CHECK(n == 0 ? s.flags == flags && s.temporaryFlags == temporary : *script::flag(s, n));
		PT_CHECK(n != 1000 || (s.flags[125] == 1 && s.temporaryFlags == temporary));
		PT_CHECK(n != 0x4001 || (s.flags == flags && s.temporaryFlags[0] == 2));
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(setFlagNamed).u16(1000).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && !script::step(s, commands, one(file), {}));
	}
	// 566: the cases tools/harness/script_story.py ran, both 566s in one step.
	{
		auto run = [&](std::array<script::Record, 4> before, std::uint16_t second, bool told)
			-> std::optional<std::array<script::Record, 4>> {
			Builder f(1);
			f.entry(0);
			f.op(addRecord).u16(5).op(addRecord).u16(second).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			s.group2 = before;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}));
			script::Input in;
			if (told) {
				in.date = std::array<std::uint8_t, 4>{6, 4, 1, 26};
				in.place = 1;
			}
			if (!script::step(s, commands, one(file), in)) {
				return std::nullopt;
			}
			PT_CHECK(s.contexts.empty());
			return s.group2;
		};
		using Records = std::array<script::Record, 4>;
		const script::Record five{6, 0, {6, 4, 1, 26}, 5, 1};
		PT_CHECK((run({}, 2, true) == Records{five, {}, {}, {}}));
		const script::Record old{6, 3, {1, 1, 1, 20}, 9, 7};
		PT_CHECK((run({old}, 2, true) == Records{five, {}, {}, {}}));
		const script::Record other{5, 1, {}, 0, 0};
		PT_CHECK((run({other}, 2, true) == Records{other, five, {}, {}}));
		PT_CHECK((!run({other, other, other, other}, 2, true)));
		PT_CHECK(!run({}, 2, false));
	}
	// 445: the facing as tools/harness/script_facing.py set it, into a variable; no field, no answer.
	for (const std::uint8_t way : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{3}}) {
		Builder f(1);
		f.entry(0);
		f.op(playerFacing).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		script::ScriptState blind = s;
		script::Input in;
		in.facing = way;
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty() && script::variable(s, 0x8004) == way);
		PT_CHECK(!script::step(blind, commands, one(file), {}));
	}
	// 190 asks the field for a warp (values; a variable for the zone; the second operand unused) and waits until the
	// field has made it; a facing past 3 stops.
	{
		Builder f(1);
		f.entry(0);
		f.op(warpPlayer).u16(0x8004).u16(77).u16(5).u16(6).u16(3).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 411) && script::start(s, one(file), {0, 0, 0}));
		for (int k = 0; k < 2; ++k) {
			PT_CHECK(script::step(s, commands, one(file), {}) && (s.warpTo == script::WarpTo{411, 5, 6, 3}) &&
					 s.contexts.size() == 1);
		}
		PT_CHECK(script::load(script::save(s)) == s);
		s.warpTo.reset();
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty() && script::variable(s, 0x4000) == 1);
		Builder b(1);
		b.entry(0);
		b.op(warpPlayer).u16(411).u16(0).u16(5).u16(6).u16(4).op(cmd::end);
		script::ScriptState e;
		PT_CHECK(!runAll(e, b.done()));
	}
	// 328 opens shop list L (a value) and waits until whoever runs the shop clears it; L past 19 stops. 327 opens the
	// badge mart, its operand unused.
	{
		Builder f(1);
		f.entry(0);
		f.op(openShop).u16(0x8004).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 8) && script::start(s, one(file), {0, 0, 0}));
		for (int k = 0; k < 3; ++k) {
			PT_CHECK(script::step(s, commands, one(file), {}) && (s.shop == script::Shop{false, 8}) && s.contexts.size() == 1);
		}
		s.shop.reset();
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty() && script::variable(s, 0x4000) == 1);
		Builder g(1);
		g.entry(0);
		g.op(openBadgeShop).u16(9).op(cmd::end);
		const Blob gf = g.done();
		script::ScriptState badge;
		PT_CHECK(script::start(badge, one(gf), {0, 0, 0}) && script::step(badge, commands, one(gf), {}));
		PT_CHECK((badge.shop == script::Shop{true, 0}) && badge.contexts.size() == 1 && script::load(script::save(badge)) == badge);
		Builder b(1);
		b.entry(0);
		b.op(openShop).u16(20).op(cmd::end);
		script::ScriptState e;
		PT_CHECK(!runAll(e, b.done()));
	}
	// 329 and 330 open a shop of goods of kind 1 or 2, the list a value (2 and 7 lists), and wait until whoever runs it
	// clears it; a list past them stops (tools/harness/script_goods_shop.py).
	{
		const auto opened = [&](std::uint16_t command, std::uint16_t list) -> std::optional<script::GoodsShop> {
			Builder f(1);
			f.entry(0);
			f.op(command).u16(0x8004).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
			const Blob goodsf = f.done();
			script::ScriptState s;
			if (!script::setVariable(s, 0x8004, list) || !script::start(s, one(goodsf), {0, 0, 0})) {
				return std::nullopt;
			}
			for (int k = 0; k < 3; ++k) {
				if (!script::step(s, commands, one(goodsf), {}) || s.contexts.size() != 1 || !s.goodsShop ||
					script::load(script::save(s)) != s) {
					return std::nullopt;
				}
			}
			const script::GoodsShop shop = *s.goodsShop;
			s.goodsShop.reset();
			if (!script::step(s, commands, one(goodsf), {}) || !s.contexts.empty() || script::variable(s, 0x4000) != 1) {
				return std::nullopt;
			}
			return shop;
		};
		PT_CHECK((opened(openGoodsShop, 1) == script::GoodsShop{1, 1}));
		PT_CHECK((opened(openShop330, 6) == script::GoodsShop{2, 6}));
		PT_CHECK(!opened(openGoodsShop, 2) && !opened(openShop330, 7));
		// 728: its list is a byte as written; the shop is of kind 3 (tools/harness/script_goods_shop.py).
		const auto bp = [&](std::uint8_t list) -> std::optional<script::GoodsShop> {
			Builder f(1);
			f.entry(0);
			f.op(openBattlePointsShop).u8(list).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
			const Blob bpf = f.done();
			script::ScriptState s;
			if (!script::start(s, one(bpf), {0, 0, 0}) || !script::step(s, commands, one(bpf), {}) || !s.goodsShop ||
				!script::step(s, commands, one(bpf), {}) || s.contexts.size() != 1) {
				return std::nullopt;
			}
			const script::GoodsShop shop = *s.goodsShop;
			s.goodsShop.reset();
			PT_CHECK(script::step(s, commands, one(bpf), {}) && s.contexts.empty() && script::variable(s, 0x4000) == 1);
			return shop;
		};
		PT_CHECK((bp(0) == script::GoodsShop{3, 0}) && (bp(1) == script::GoodsShop{3, 1}) && !bp(2));
	}
	// 812, as tools/harness/script_spots.py ran it: a spot sets its bit and asks for sound 0x5CF; a miss, or another
	// table, changes nothing; completing 0x7F gives 0x104.
	{
		const auto mark = [&](std::uint16_t mask, std::uint16_t table, std::uint16_t x, std::uint16_t y) {
			Builder f(1);
			f.entry(0);
			f.op(markSpot).u16(0x8004).u16(table).u16(x).u16(y).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::setVariable(s, 0x8004, mask) && script::start(s, one(file), {0, 0, 0}));
			PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty());
			return std::pair{*script::variable(s, 0x8004), s.sounds};
		};
		using Sounds = std::vector<std::uint16_t>;
		PT_CHECK((mark(0, 588, 5, 5) == std::pair{std::uint16_t{2}, Sounds{0x5CF}}));
		PT_CHECK((mark(0, 590, 11, 7) == std::pair{std::uint16_t{0x40}, Sounds{0x5CF}}));
		PT_CHECK((mark(0, 592, 9, 9) == std::pair{std::uint16_t{0x40}, Sounds{0x5CF}}));
		PT_CHECK((mark(0, 588, 6, 6) == std::pair{std::uint16_t{0}, Sounds{}}));
		PT_CHECK((mark(0, 589, 4, 7) == std::pair{std::uint16_t{0}, Sounds{}}));
		PT_CHECK((mark(0, 588, 7, 4) == std::pair{std::uint16_t{0}, Sounds{}}));
		PT_CHECK(mark(0x7E, 588, 4, 7).first == 0x104 && mark(0x7F, 592, 5, 5).first == 0x104);
	}
	// 64-67, as tools/harness/script_menu.py ran them: keys count from 5 frames after 67, A gives the option's value
	// and the script goes on 4 frames later; down moves (no wrap with 2 options), B cancels only with cancel 1.
	{
		const auto run = [&](std::uint16_t command, std::uint8_t cancel, std::vector<std::pair<int, std::uint16_t>> keys,
							 std::size_t count = 2, std::uint16_t add = addOption) -> std::pair<std::optional<std::uint16_t>, int> {
			Builder f(1);
			f.entry(0);
			f.op(command).u8(20).u8(1).u8(0).u8(cancel).u16(0x8004);
			const bool list = command == setUpList || add == addListOption;
			for (std::size_t i = 0; i < count; ++i) {
				if (list) {
					f.op(addListOption).u16(static_cast<std::uint16_t>(i)).u16(0xFF).u16(static_cast<std::uint16_t>(0x107 + 2 * i));
				} else if (add == addValuesOption) {
					// The first option's entry and value come from 0x8005 and 0x8006.
					const auto n = static_cast<std::uint16_t>(i);
					f.op(add).u16(i == 0 ? 0x8005 : n).u16(i == 0 ? 0x8006 : static_cast<std::uint16_t>(7 + 2 * n));
				} else {
					f.op(addOption).u8(static_cast<std::uint8_t>(i)).u8(static_cast<std::uint8_t>(7 + 2 * i));
				}
			}
			f.op(list ? showList : showMenu).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::setVariable(s, 0x8005, 279) && script::setVariable(s, 0x8006, 0x123));
			PT_CHECK(script::start(s, one(file), {0, 2, 0}) && script::step(s, commands, one(file), {}));
			PT_CHECK(s.menu && s.menu->shown && script::variable(s, 0x8004) == script::kMenuAsking);
			PT_CHECK(add != addValuesOption || s.menu->options.at(0) == (script::MenuOption{279, 0x123}));
			PT_CHECK(s.menu->bank == (command == setUpOwnMenu || command == setUpOwnMenuToo ? 2 : 361) && s.menu->list == list);
			PT_CHECK(script::load(script::save(s)) == s);
			for (int k = 1; k < 80; ++k) {
				script::Input in;
				for (const auto &[at, key] : keys) {
					if (at == k) {
						in.pressed = key;
						in.press = key == script::pad::a;
					}
				}
				PT_CHECK(script::step(s, commands, one(file), in));
				if (s.contexts.empty()) {
					PT_CHECK(!s.menu && script::variable(s, 0x4000) == 1);
					return {*script::variable(s, 0x8004), k};
				}
			}
			return {std::nullopt, 0};
		};
		using script::pad::a, script::pad::b, script::pad::down, script::pad::up;
		PT_CHECK((run(setUpMenu, 1, {{20, a}}) == std::pair{std::optional<std::uint16_t>{7}, 24}));
		// 5 frames after a press on an odd frame, and one more with 65 or 69 (tools/harness/script_menu.py).
		PT_CHECK((run(setUpMenu, 1, {{4, a}, {5, a}}) == std::pair{std::optional<std::uint16_t>{7}, 10}));
		PT_CHECK((run(setUpMenu, 1, {{31, a}}).second == 36));
		PT_CHECK((run(setUpOwnMenu, 1, {{20, a}}).second == 25 && run(setUpOwnMenuToo, 1, {{20, a}}).second == 25));
		PT_CHECK((run(setUpMenu, 1, {{10, down}, {16, down}, {24, a}}).first == 9));
		PT_CHECK((run(setUpMenu, 1, {{10, b}}).first == script::kMenuCancelled));
		PT_CHECK((run(setUpMenu, 0, {{10, b}, {20, a}}).first == 7));
		PT_CHECK((run(setUpOwnMenu, 1, {{10, down}, {20, a}}).first == 9));
		// 69 runs as 65 (tools/harness/script_menu.py).
		PT_CHECK((run(setUpOwnMenuToo, 1, {{10, down}, {20, a}}).first == 9));
		PT_CHECK((run(setUpOwnMenuToo, 1, {{10, b}}).first == script::kMenuCancelled));
		// 669 (tools/harness/script_menu_values.py): 66's flow, with the entry and value as values, kept whole.
		PT_CHECK((run(setUpMenu, 1, {{20, a}}, 2, addValuesOption) == std::pair{std::optional<std::uint16_t>{0x123}, 24}));
		PT_CHECK((run(setUpMenu, 1, {{10, down}, {20, a}}, 2, addValuesOption).first == 9));
		// With 4 options up from the first wraps to the last.
		PT_CHECK((run(setUpMenu, 1, {{10, up}, {20, a}}, 4).first == 13));
		// 68-71 (tools/harness/script_listmenu.py): the same answers and frames, 70's value by its low byte; the list
		// does not wrap.
		PT_CHECK((run(setUpList, 1, {{20, a}}) == std::pair{std::optional<std::uint16_t>{7}, 24}));
		PT_CHECK((run(setUpOwnMenu, 1, {{20, a}}, 2, addListOption).second == 25));
		PT_CHECK((run(setUpList, 1, {{10, down}, {16, down}, {24, a}}).first == 9));
		PT_CHECK((run(setUpList, 1, {{10, b}}).first == script::kMenuCancelled));
		PT_CHECK((run(setUpList, 0, {{10, b}, {20, a}}).first == 7));
		PT_CHECK((run(setUpList, 1, {{10, up}, {20, a}}, 5).first == 7));
		// 70 and 71 after 64, 65 or 69 make the same list, which does not wrap (tools/harness/script_listmenu.py).
		for (const std::uint16_t c : {setUpMenu, setUpOwnMenu, setUpOwnMenuToo}) {
			PT_CHECK((run(c, 1, {{10, down}, {20, a}}, 2, addListOption).first == 9));
			PT_CHECK((run(c, 1, {{10, b}}, 2, addListOption).first == script::kMenuCancelled));
			PT_CHECK((run(c, 1, {{10, up}, {20, a}}, 4, addListOption).first == 7));
		}
		Builder none(1);
		none.entry(0);
		none.op(addOption).u8(0).u8(1).op(cmd::end);
		script::ScriptState e;
		PT_CHECK(!runAll(e, none.done()));
	}
	// 391 asks the field to place: values (a variable for x), in order; a facing past 3 stops.
	{
		Builder f(1);
		f.entry(0);
		f.op(placePerson).u16(0).u16(0x8004).u16(0).u16(7).u16(3);
		f.op(placePerson).u16(255).u16(1).u16(2).u16(3).u16(0).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 6) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty());
		PT_CHECK((s.placements == std::vector<script::Placement>{{0, 6, 0, 7, 3}, {255, 1, 2, 3, 0}}));
		Builder b(1);
		b.entry(0);
		b.op(placePerson).u16(0).u16(1).u16(0).u16(1).u16(4).op(cmd::end);
		script::ScriptState e;
		PT_CHECK(!runAll(e, b.done()));
	}
	// 390 asks the field to move templates: values (a variable for x), in order, in the same frame
	// (tools/harness/script_template.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(moveTemplate).u16(0).u16(0x8004).u16(7);
		f.op(moveTemplate).u16(0x7E).u16(1).u16(2).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 6) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty());
		PT_CHECK((s.templateMoves == std::vector<script::TemplateMove>{{0, 6, 7}, {0x7E, 1, 2}}));
	}
	// 824 asks the field for the lift and goes on in the same frame.
	{
		Builder f(1);
		f.entry(0);
		f.op(liftPerson).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty() && s.lift);
	}
	// 813, 814 and 825: go on in the same frame while everyone has ground; fail with someone without, or with no field.
	for (const auto &[command, ungrounded] :
		 {std::pair{showPeople, std::optional<bool>{false}}, {showPeople, std::optional<bool>{true}},
		  {showPeople, std::optional<bool>{}}, {unshowPeople, std::optional<bool>{false}},
		  {unshowPeople, std::optional<bool>{true}}, {unshowLifted, std::optional<bool>{false}},
		  {unshowLifted, std::optional<bool>{true}}}) {
		Builder f(1);
		f.entry(0);
		f.op(command).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		script::Input in;
		in.ungrounded = ungrounded;
		const bool ran = script::step(s, commands, one(file), in).has_value();
		PT_CHECK(ran == (ungrounded == false) && (!ran || s.contexts.empty()));
	}
	// 100 asks the field to place a person, after the template moves asked before it; a variable works for the id.
	{
		Builder f(1);
		f.entry(0);
		f.op(addPerson).u16(0x8004);
		f.op(moveTemplate).u16(0).u16(6).u16(7);
		f.op(addPerson).u16(0).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 3) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty());
		PT_CHECK((s.additions == std::vector<script::Addition>{{3, 0}, {0, 1}}));
	}
	// 392 asks the field to change a template's movement (values; a variable works), in order with 390's moves; 505
	// reads its value and changes nothing, in the same frame (tools/harness/script_add.py, script_nothing.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(moveTemplate).u16(0).u16(6).u16(7).op(setTemplateMovement).u16(0).u16(0x8004);
		f.op(nothing505).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 15) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty());
		PT_CHECK((s.templateMoves ==
				  std::vector<script::TemplateMove>{{0, 6, 7}, {0, 0, 0, script::TemplateMove::What::Movement, 15}}));
		PT_CHECK(script::variable(s, 0x8004) == 15);
	}
	// 411: the cases tools/harness/script_fit.py ran, the slot through a variable too; it fails with no party.
	{
		auto fit = [&](std::optional<std::uint8_t> slots, std::uint16_t left) -> std::optional<std::uint16_t> {
			Builder f(1);
			f.entry(0);
			f.op(countFitBut).u16(0x8004).u16(0x8005).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::setVariable(s, 0x8005, left) && script::start(s, one(file), {0, 0, 0}));
			script::Input in;
			in.fitSlots = slots;
			if (!script::step(s, commands, one(file), in) || !s.contexts.empty()) {
				return std::nullopt;
			}
			return *script::variable(s, 0x8004);
		};
		PT_CHECK(fit(0b001, 6) == 1 && fit(0b001, 0) == 0 && fit(0b001, 1) == 1);
		PT_CHECK(fit(0b011, 6) == 2 && fit(0b011, 1) == 1 && fit(0, 6) == 0 && fit(0b111111, 9) == 6);
		PT_CHECK(!fit(std::nullopt, 6));
	}
	// 281 answers the party's virus mark and fails with no party; 354 clears flag 0x961 alone (script_virus.py).
	{
		auto virus = [&](std::optional<bool> infected) -> std::optional<std::uint16_t> {
			Builder f(1);
			f.entry(0);
			f.op(anyVirus).u16(0x8004).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::setVariable(s, 0x8004, 0x77) && script::start(s, one(file), {0, 0, 0}));
			script::Input in;
			in.infected = infected;
			if (!script::step(s, commands, one(file), in) || !s.contexts.empty()) {
				return std::nullopt;
			}
			return *script::variable(s, 0x8004);
		};
		PT_CHECK(virus(false) == 0 && virus(true) == 1 && !virus(std::nullopt));
		for (const bool before : {true, false}) {
			Builder f(1);
			f.entry(0);
			f.op(clearCompanion).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::setFlag(s, 0x960, true) && script::setFlag(s, 0x961, before) && script::setFlag(s, 0x962, true));
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}) && s.contexts.empty());
			PT_CHECK(script::flag(s, 0x960) == true && script::flag(s, 0x961) == false && script::flag(s, 0x962) == true);
		}
	}
	// 394 asks for a warp's new tile, its three operands values (tools/harness/script_movewarp.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(moveWarp).u16(1).u16(7).u16(9).op(moveWarp).u16(0x8006).u16(0x8004).u16(0x8005).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 3) && script::setVariable(s, 0x8005, 4) && script::setVariable(s, 0x8006, 0));
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}) && s.contexts.empty());
		PT_CHECK((s.warpMoves == std::vector<script::WarpMove>{{1, 7, 9}, {0, 3, 4}}));
	}
	// 303 answers whether a record of section 14's second group is in use and goes on at the next step, failing past
	// record 4 or with no save (tools/harness/script_slots.py).
	{
		for (const std::uint16_t x : std::array<std::uint16_t, 3>{2, 1, 5}) {
			Builder pb(1);
			pb.entry(0);
			pb.op(photoUsed).u16(x).u16(0x8004).op(cmd::end);
			const Blob photof = pb.done();
			script::Input in;
			in.usedPhotos = 0b100;
			script::ScriptState ps;
			PT_CHECK(script::start(ps, one(photof), {0, 0, 0}));
			if (x == 5) {
				PT_CHECK(!script::step(ps, commands, one(photof), in));
				continue;
			}
			PT_CHECK(script::step(ps, commands, one(photof), in) && ps.contexts.size() == 1);
			PT_CHECK(script::variable(ps, 0x8004) == (x == 2 ? 1 : 0));
		}
		Builder nb(1);
		nb.entry(0);
		nb.op(photoUsed).u16(0).u16(0x8004).op(cmd::end);
		const Blob none = nb.done();
		script::ScriptState ns;
		PT_CHECK(script::start(ns, one(none), {0, 0, 0}) && !script::step(ns, commands, one(none), {}));
	}
	// 787 changes nothing and goes on (tools/harness/script_heap.py); 754 writes tag 9 to the special slot and clears the rest; 302 answers a section 14 record's use and goes on at
	// the next step, failing past record 10 or with no save (tools/harness/script_slots.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(checkHeaps).u16(0).op(checkHeaps).u16(0x8004).op(resetSpecialSlot).op(recordUsed).u16(3).u16(0x8004).op(recordUsed).u16(2).u16(0x8005).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		script::Input in;
		in.usedRecords = 0b1000;
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.size() == 1 && script::variable(s, 0x8004) == 1);
		PT_CHECK(s.specialSlot && (*s.specialSlot)[0] == 9 &&
				 std::ranges::count(*s.specialSlot, std::uint8_t{0}) == static_cast<std::ptrdiff_t>(script::kSpecialSlotSize - 1));
		PT_CHECK(script::load(script::save(s)) == s);
		PT_CHECK(script::step(s, commands, one(file), in) && script::variable(s, 0x8005) == 0);
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty());
		for (const std::uint16_t x : std::array<std::uint16_t, 2>{0, 11}) {
			Builder g(1);
			g.entry(0);
			g.op(recordUsed).u16(x).u16(0x8004).op(cmd::end);
			const Blob bad = g.done();
			script::ScriptState t;
			PT_CHECK(script::start(t, one(bad), {0, 0, 0}) && !script::step(t, commands, one(bad), x == 0 ? script::Input{} : in));
		}
	}
	// 782 opens the phrase screen with its variable at 0 and waits until whoever runs it clears `screen`
	// (tools/harness/script_phrase_screen.py).
	{
		Builder pb(1);
		pb.entry(0);
		pb.op(phraseScreen).u16(0x4080).op(cmd::end);
		const Blob phraseFile = pb.done();
		script::ScriptState ps;
		PT_CHECK(script::setVariable(ps, 0x4080, 0x1234) && script::start(ps, one(phraseFile), {0, 0, 0}));
		PT_CHECK(script::step(ps, commands, one(phraseFile), {}) && script::step(ps, commands, one(phraseFile), {}));
		PT_CHECK(!ps.contexts.empty() && ps.screen == script::Screen::Phrase && ps.screenVariable == 0x4080);
		PT_CHECK(script::variable(ps, 0x4080) == 0 && script::load(script::save(ps)) == ps);
		ps.screen.reset();
		PT_CHECK(script::setVariable(ps, 0x4080, 1) && script::step(ps, commands, one(phraseFile), {}));
		PT_CHECK(ps.contexts.empty() && script::variable(ps, 0x4080) == 1);
	}
	// 606 starts the prop's rounds and goes on; 607 then goes on at the end of the first round at least 8 frames off
	// and parks it, and a later 607 waits 6 frames; 607 with no rounds started fails
	// (tools/harness/script_prop_rounds.py).
	for (const auto &[at, goesOn] : {std::pair<int, int>{157, 253}, {241, 253}, {245, 253}, {249, 375}, {407, 497}}) {
		Builder pb(2);
		pb.entry(0);
		pb.op(startPropRounds).op(cmd::end);
		pb.entry(1);
		pb.op(parkPropRounds).op(setNumber).u16(0x4000).u16(1).op(parkPropRounds).op(setNumber).u16(0x4001).u16(1);
		pb.op(cmd::end);
		const Blob propFile = pb.done();
		script::ScriptState ps;
		PT_CHECK(script::start(ps, one(propFile), {0, 0, 0}) && script::step(ps, commands, one(propFile), {}));
		PT_CHECK(ps.contexts.empty() && (ps.propRounds == script::PropRounds{}));
		{
			script::ScriptState zoned;
			script::Input in;
			in.zone = 494;
			PT_CHECK(script::start(zoned, one(propFile), {0, 0, 0}));
			PT_CHECK(script::step(zoned, commands, one(propFile), in));
			PT_CHECK(zoned.propRounds && zoned.propRounds->zone == 494 && script::load(script::save(zoned)) == zoned);
		}
		for (int f = 1; f < at; ++f) {
			PT_CHECK(script::step(ps, commands, one(propFile), {}));
		}
		// The frame's counters move before its commands run, so 607 sees `at`.
		PT_CHECK(ps.propRounds->elapsed == at - 1 && script::start(ps, one(propFile), {0, 0, 1}));
		int frame = at;
		for (; frame < at + 1000 && script::variable(ps, 0x4000) == 0; ++frame) {
			PT_CHECK(script::step(ps, commands, one(propFile), {}));
		}
		PT_CHECK(frame - 1 == goesOn && ps.propRounds->parked && script::load(script::save(ps)) == ps);
		const int parkedAt = frame - 1;
		for (; frame < parkedAt + 100 && script::variable(ps, 0x4001) == 0; ++frame) {
			PT_CHECK(script::step(ps, commands, one(propFile), {}));
		}
		PT_CHECK(frame - 1 == parkedAt + script::kPropParkedFrames);
	}
	{
		Builder pb(1);
		pb.entry(0);
		pb.op(parkPropRounds).op(cmd::end);
		const Blob propFile = pb.done();
		script::ScriptState ps;
		PT_CHECK(script::start(ps, one(propFile), {0, 0, 0}) && !script::step(ps, commands, one(propFile), {}));
	}
	// 735 gives one field draw's low four bits and goes on at once; it fails with no generator
	// (tools/harness/script_field_nibble.py).
	{
		Builder nb(1);
		nb.entry(0);
		nb.op(fieldNibble).u16(0x4080).op(cmd::end);
		const Blob nibbleFile = nb.done();
		for (const std::uint32_t seed : {0x12345678u, 0xFFFFFFFFu, 0x89ABCDEFu}) {
			script::ScriptState ns;
			script::Input given;
			given.fieldSeed = seed;
			const std::uint32_t after = seed * 0x41C64E6Du + 0x6073u;
			PT_CHECK(script::start(ns, one(nibbleFile), {0, 0, 0}) && script::step(ns, commands, one(nibbleFile), given));
			PT_CHECK(ns.contexts.empty() && script::variable(ns, 0x4080) == (after >> 16 & 0xF) && ns.fieldSeed == after);
		}
		script::ScriptState ns;
		PT_CHECK(script::start(ns, one(nibbleFile), {0, 0, 0}) && !script::step(ns, commands, one(nibbleFile), {}));
	}
	// 428 fails with no party or no egg ready, and otherwise opens the hatch and waits until it is over
	// (tools/harness/script_hatch.py).
	{
		Builder hb(1);
		hb.entry(0);
		hb.op(hatch).op(cmd::end);
		const Blob hatchFile = hb.done();
		for (const std::optional<bool> ready : {std::optional<bool>{}, std::optional<bool>{false}}) {
			script::ScriptState hs;
			script::Input given;
			given.eggReady = ready;
			PT_CHECK(script::start(hs, one(hatchFile), {0, 0, 0}) && !script::step(hs, commands, one(hatchFile), given));
		}
		script::ScriptState hs;
		script::Input given;
		given.eggReady = true;
		PT_CHECK(script::start(hs, one(hatchFile), {0, 0, 0}) && script::step(hs, commands, one(hatchFile), given));
		PT_CHECK(hs.screen == script::Screen::Hatch && script::load(script::save(hs)) == hs);
		hs.screen.reset();
		PT_CHECK(script::step(hs, commands, one(hatchFile), given) && hs.contexts.empty());
	}
	// 525 starts effect 4 and its poll gives 1 once kEffectFourFrames have passed, the loop polling at each step as file
	// 237 does; effect 0's poll does not end effect 4; unused modes fail (tools/harness/script_screen_effect.py).
	{
		Builder eb(1);
		eb.entry(0);
		eb.op(screenEffect).u8(4).u16(0x4080);
		eb.label("poll");
		eb.op(screenEffect).u8(6).u16(0x4080).op(compareNumber).u16(0x4080).u16(0).op(cmd::jumpIf).u8(1).to("poll");
		eb.op(cmd::end);
		const Blob effectFile = eb.done();
		script::ScriptState es;
		PT_CHECK(script::start(es, one(effectFile), {0, 0, 0}));
		int frames = 0;
		while (!es.contexts.empty() && frames < 200 && script::step(es, commands, one(effectFile), {})) {
			++frames;
			if (frames == 50) {
				PT_CHECK(es.screenEffect && es.screenEffect->kind == 4 && script::load(script::save(es)) == es);
			}
		}
		PT_CHECK(es.contexts.empty() && !es.screenEffect && script::variable(es, 0x4080) == 1);
		PT_CHECK(frames >= script::kEffectFourFrames && frames <= script::kEffectFourFrames + 2);
		for (const std::uint8_t mode : {std::uint8_t{2}, std::uint8_t{7}, std::uint8_t{10}}) {
			Builder bad(1);
			bad.entry(0);
			bad.op(screenEffect).u8(mode).u16(0x4080).op(cmd::end);
			const Blob badFile = bad.done();
			script::ScriptState bs;
			PT_CHECK(script::start(bs, one(badFile), {0, 0, 0}) && !script::step(bs, commands, one(badFile), {}));
		}
		Builder wrong(1);
		wrong.entry(0);
		wrong.op(screenEffect).u8(4).u16(0x4080).op(screenEffect).u8(1).u16(0x4080).op(cmd::end);
		const Blob wrongFile = wrong.done();
		script::ScriptState ws;
		PT_CHECK(script::start(ws, one(wrongFile), {0, 0, 0}));
		for (int i = 0; i < 200 && !ws.contexts.empty(); ++i) {
			PT_CHECK(script::step(ws, commands, one(wrongFile), {}));
			if (ws.screenEffect) {
				ws.screenEffect->elapsed = 1000;
			}
		}
		PT_CHECK(ws.screenEffect && script::variable(ws, 0x4080) == 0);
	}
	// 371 empties the map block and keeps the ROM's bits as its kind 3; 369 then clears them; with no bits given it
	// fails (tools/harness/script_hearthome_lift.py).
	{
		Builder bb(1);
		bb.entry(0);
		bb.op(setMapBlockBits).op(cmd::end);
		const Blob bitsFile = bb.done();
		script::ScriptState bs;
		bs.liftUp = true;
		script::Input in;
		in.mapBlockBits = 0xAD0DC0;
		PT_CHECK(script::start(bs, one(bitsFile), {0, 0, 0}) && script::step(bs, commands, one(bitsFile), in));
		PT_CHECK(bs.contexts.empty() && bs.mapBlockBits == 0xAD0DC0u && !bs.liftUp);
		PT_CHECK(script::load(script::save(bs)) == bs);
		Builder lb(1);
		lb.entry(0);
		lb.op(resetLift).op(cmd::end);
		const Blob liftFile = lb.done();
		PT_CHECK(script::start(bs, one(liftFile), {0, 0, 0}) && script::step(bs, commands, one(liftFile), {}));
		PT_CHECK(!bs.mapBlockBits);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(bitsFile), {0, 0, 0}) && !script::step(none, commands, one(bitsFile), {}));
	}
	// 524 shows the message the talked-to person's event word 6 names and waits as 44 does; with no one talked to it
	// fails (tools/harness/script_talker_message.py).
	{
		Builder tb(1);
		tb.entry(0);
		tb.op(showTalkerMessage).op(cmd::end);
		const Blob talkFile = tb.done();
		script::ScriptState ts;
		script::Input in;
		in.talkerKind = 3;
		PT_CHECK(script::start(ts, one(talkFile), {0, 0, 0}) && script::step(ts, commands, one(talkFile), in));
		PT_CHECK(!ts.contexts.empty() && ts.message && ts.message->index == 3 && !ts.message->atOnce);
		PT_CHECK(ts.contexts.front().until == script::Until::MessageOut);
		script::ScriptState none;
		PT_CHECK(script::start(none, one(talkFile), {0, 0, 0}) && !script::step(none, commands, one(talkFile), {}));
	}
	// 72 shows the menu in columns filled down first: with 6 options in 2, right moves 3 on and left 3 back; with 1
	// column right does nothing; 0 columns are refused (tools/harness/script_menu_columns.py).
	{
		const auto pick = [&](std::uint8_t columns, std::vector<std::uint16_t> keys) -> std::optional<std::uint16_t> {
			Builder f(1);
			f.entry(0);
			f.op(setUpMenu).u8(7).u8(2).u8(0).u8(1).u16(0x8004);
			for (std::uint8_t e = 0; e < 6; ++e) {
				f.op(addOption).u8(e).u8(static_cast<std::uint8_t>(10 + e));
			}
			f.op(showMenuInColumns).u8(columns).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}));
			for (int frame = 0; frame < 60 && !s.contexts.empty(); ++frame) {
				script::Input in;
				const auto k = static_cast<std::size_t>(frame / 8);
				in.pressed = frame % 8 == 7 && k < keys.size() ? keys[k] : std::uint16_t{0};
				if (!script::step(s, commands, one(file), in)) {
					return std::nullopt;
				}
				if (frame == 2) {
					PT_CHECK(s.menu && s.menu->columns == columns && script::load(script::save(s)) == s);
				}
			}
			return s.contexts.empty() ? script::variable(s, 0x8004).value_or(0xFFFF) : std::optional<std::uint16_t>{};
		};
		PT_CHECK(pick(2, {script::pad::right, script::pad::a}) == 13);
		PT_CHECK(pick(2, {script::pad::down, script::pad::a}) == 11);
		PT_CHECK(pick(2, {script::pad::right, script::pad::left, script::pad::a}) == 10);
		PT_CHECK(pick(3, {script::pad::right, script::pad::right, script::pad::a}) == 14);
		PT_CHECK(pick(2, {script::pad::right, script::pad::right, script::pad::a}) == 13);
		PT_CHECK(pick(1, {script::pad::right, script::pad::a}) == 10);
		PT_CHECK(!pick(0, {script::pad::a}));
	}
	// 826 and 827 mark the menu's x and y as its right and bottom edges by bit 0 of their byte, each going on at the
	// next step; with no menu they fail (tools/harness/script_edge.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(setUpMenu).u8(20).u8(12).u8(0).u8(1).u16(0x8004).op(menuFromRight).u8(3).op(menuFromBottom).u8(2);
		f.op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		for (int i = 0; i < 4 && !s.contexts.empty(); ++i) {
			PT_CHECK(script::step(s, commands, one(file), {}));
		}
		PT_CHECK(s.contexts.empty() && s.menu && s.menu->fromRight && !s.menu->fromBottom);
		PT_CHECK(script::load(script::save(s)) == s);
		Builder g(1);
		g.entry(0);
		g.op(menuFromRight).u8(1).op(cmd::end);
		const Blob bare = g.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(bare), {0, 0, 0}) && !script::step(t, commands, one(bare), {}));
	}
	// 393 asks for a template's facing (values); 439 draws once from the field generator, writes the draw's high half
	// % n and goes on at the next step, failing for n 0 or with no generator; 45 shows the message its value's low byte
	// names, as 44 (tools/harness/script_add.py, script_random.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(setTemplateFacing).u16(0).u16(0x8004).op(randomBelow).u16(0x8005).u16(10);
		f.op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 2) && script::start(s, one(file), {0, 0, 0}));
		script::Input in;
		in.fieldSeed = 0x1234ABCD;
		const std::uint32_t after = 0x1234ABCDu * 0x41C64E6Du + 0x6073u;
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.size() == 1 && script::variable(s, 0x4000) == 0);
		PT_CHECK((s.templateMoves == std::vector<script::TemplateMove>{{0, 0, 0, script::TemplateMove::What::Facing, 2}}));
		PT_CHECK(script::variable(s, 0x8005) == (after >> 16) % 10 && s.fieldSeed == after);
		PT_CHECK(script::step(s, commands, one(file), in) && s.contexts.empty() && script::variable(s, 0x4000) == 1);
		for (const auto &[n, seed] : {std::pair<std::uint16_t, std::optional<std::uint32_t>>{0, 1}, {10, std::nullopt}}) {
			Builder b(1);
			b.entry(0);
			b.op(randomBelow).u16(0x8005).u16(n).op(cmd::end);
			const Blob bad = b.done();
			script::ScriptState e;
			script::Input given;
			given.fieldSeed = seed;
			PT_CHECK(script::start(e, one(bad), {0, 0, 0}) && !script::step(e, commands, one(bad), given));
		}
		// 440 as 439 (tools/harness/script_random.py): one draw, high half % n, at the next frame.
		{
			Builder b(1);
			b.entry(0);
			b.op(randomBelowToo).u16(0x8005).u16(100).op(cmd::end);
			const Blob file440 = b.done();
			script::ScriptState e;
			script::Input given;
			given.fieldSeed = 0x1234ABCD;
			const std::uint32_t next = 0x1234ABCDu * 0x41C64E6Du + 0x6073u;
			PT_CHECK(script::start(e, one(file440), {0, 0, 0}) && script::step(e, commands, one(file440), given));
			PT_CHECK(!e.contexts.empty() && script::variable(e, 0x8005) == (next >> 16) % 100 && e.fieldSeed == next);
			PT_CHECK(script::step(e, commands, one(file440), given) && e.contexts.empty());
		}
		// 658 draws once: the high half % 101 at most P gives 1, in the same frame
		// (tools/harness/script_percent.py).
		const auto rolled = [&](std::uint8_t p, std::uint32_t seed) -> std::optional<int> {
			Builder pr(1);
			pr.entry(0);
			pr.op(percentRoll).u8(p).u16(0x4000).op(cmd::end);
			const Blob prf = pr.done();
			script::ScriptState ps;
			script::Input given;
			given.fieldSeed = seed;
			if (!script::start(ps, one(prf), {0, 0, 0}) || !script::step(ps, commands, one(prf), given) ||
				!ps.contexts.empty() || ps.fieldSeed != seed * 0x41C64E6Du + 0x6073u) {
				return std::nullopt;
			}
			return script::variable(ps, 0x4000).value_or(0xFFFF);
		};
		constexpr std::uint16_t kFaces = 101;
		for (std::uint32_t seed = 0; seed < 300; ++seed) {
			const std::uint16_t r = static_cast<std::uint16_t>(((seed * 0x41C64E6Du + 0x6073u) >> 16) % kFaces);
			PT_CHECK(rolled(10, seed) == (r <= 10 ? 1 : 0) && rolled(0, seed) == (r == 0 ? 1 : 0));
			PT_CHECK(rolled(150, seed) == 1 && rolled(100, seed) == 1);
		}
		Builder g(1);
		g.entry(0);
		g.op(showMessageBy).u16(0x8004).op(cmd::end);
		const Blob gf = g.done();
		script::ScriptState shown;
		PT_CHECK(script::setVariable(shown, 0x8004, 0x0105) && script::start(shown, one(gf), {0, 0, 0}));
		PT_CHECK(script::step(shown, commands, one(gf), {}) && shown.message && shown.message->index == 5);
		PT_CHECK(shown.contexts.size() == 1 && shown.contexts[0].until == script::Until::MessageOut);
		// 621: the number a u16 as written, in other glyphs (tools/harness/script_other_glyphs.py).
		Builder og(1);
		og.entry(0);
		og.op(showOtherGlyphs).u16(0x105).op(cmd::end);
		const Blob ogf = og.done();
		script::ScriptState glyphs;
		PT_CHECK(script::start(glyphs, one(ogf), {0, 0, 0}) && script::step(glyphs, commands, one(ogf), {}));
		PT_CHECK((glyphs.message == script::Message{0, 0x105, true}) && script::load(script::save(glyphs)) == glyphs);
		PT_CHECK(glyphs.contexts.size() == 1 && glyphs.contexts[0].until == script::Until::MessageOut);
	}
	// 81 stops the field music for whoever plays it, its operand unused, in the same frame
	// (tools/harness/script_quiet.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(stopMusic).u16(0x1234).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
		PT_CHECK(s.contexts.empty() && s.musicStopped);
	}
	// 438: every hour as tools/harness/script_period.py ran it, in the same frame; it fails with no hour or past 23.
	{
		auto period = [&](std::optional<std::uint8_t> hour) -> std::optional<std::uint16_t> {
			Builder f(1);
			f.entry(0);
			f.op(timeOfDay).u16(0x8004).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}));
			script::Input in;
			in.hour = hour;
			if (!script::step(s, commands, one(file), in) || !s.contexts.empty()) {
				return std::nullopt;
			}
			return *script::variable(s, 0x8004);
		};
		std::vector<std::uint16_t> seen;
		for (std::uint8_t h = 0; h < 24; ++h) {
			seen.push_back(period(h).value_or(99));
		}
		PT_CHECK((seen == std::vector<std::uint16_t>{4, 4, 4, 4, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 3, 3, 3, 3}));
		PT_CHECK(!period(std::nullopt) && !period(24));
	}
	// 645: the cases tools/harness/script_warps.py ran, with seeds found the same way; a second 645 in the step draws on
	// from the first; it fails without the player's tile or the generator.
	{
		const auto next = [](std::uint32_t x) { return x * 0x41C64E6Du + 0x6073u; };
		const auto seedFor = [&](bool low) {
			for (std::uint32_t k = 1;; ++k) {
				const auto first = next(k) >> 16, second = next(next(k)) >> 16;
				if ((first % 100 < 25) == low && (low || second % 6 == 2)) {
					return k;
				}
			}
		};
		const std::uint32_t two = seedFor(false), low = seedFor(true);
		struct Asked {
			std::vector<script::WarpChange> changes;
			std::optional<std::uint32_t> seed;
		};
		auto pick = [&](std::uint16_t a, std::uint16_t b, std::array<std::uint16_t, 2> at, std::optional<std::uint32_t> seed,
						int times = 1) -> std::optional<Asked> {
			Builder f(1);
			f.entry(0);
			for (int k = 0; k < times; ++k) {
				f.op(pickWarps).u16(a).u16(b);
			}
			f.op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}));
			script::Input in;
			in.playerAt = at;
			in.fieldSeed = seed;
			if (!script::step(s, commands, one(file), in) || !s.contexts.empty()) {
				return std::nullopt;
			}
			return Asked{s.warpChanges, s.fieldSeed};
		};
		using W = std::vector<script::WarpChange>;
		auto got = pick(0, 0, {11, 1}, two);
		PT_CHECK(got && (got->changes == W{{1, 273}, {2, 273}, {3, 273}}) && got->seed == next(next(two)));
		got = pick(1, 0, {11, 1}, two);
		PT_CHECK(got && got->changes.size() == 3 && got->changes[0].zone == 523);
		got = pick(0, 0, {11, 1}, low);
		PT_CHECK(got && got->changes[0].zone == 269 && got->seed == next(low));
		got = pick(3, 0, {11, 1}, two);
		PT_CHECK(got && got->changes[0].zone == 270 && !got->seed);
		got = pick(0, 30, {11, 1}, two);
		PT_CHECK(got && got->changes[0].zone == 268 && !got->seed);
		got = pick(0, 0, {20, 1}, two);
		PT_CHECK(got && (got->changes == W{{0, 273}, {2, 273}, {3, 273}}));
		got = pick(0, 0, {11, 20}, two);
		PT_CHECK(got && (got->changes == W{{0, 273}, {1, 273}, {3, 273}}));
		got = pick(0, 0, {11, 5}, two);
		PT_CHECK(got && got->changes.size() == 4);
		got = pick(0, 0, {3, 1}, two);
		PT_CHECK(got && (got->changes == W{{0, 273}, {1, 273}, {2, 273}}));
		got = pick(0, 0, {11, 1}, two, 2);
		const std::uint32_t second = next(next(two));
		const std::uint32_t after = (next(second) >> 16) % 100 < 25 ? next(second) : next(next(second));
		PT_CHECK(got && got->changes.size() == 6 && got->seed == after);
		PT_CHECK(!pick(0, 0, {11, 1}, std::nullopt));
	}
	// 484 gives the byte it is given, whole, and goes on at once; it fails without one
	// (tools/harness/script_frontier_byte.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(readFrontierByte).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		for (const std::uint8_t byte : std::array<std::uint8_t, 5>{0, 1, 5, 0x80, 0xFF}) {
			script::ScriptState s;
			script::Input in;
			in.frontierByte = byte;
			PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
			PT_CHECK(s.contexts.empty() && script::variable(s, 0x8004) == byte);
		}
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && !script::step(s, commands, one(file), {}));
	}
	// 480: the cases tools/harness/script_frontier_prize.py ran; it fails without the save's values.
	{
		Builder f(1);
		f.entry(0);
		f.op(rankTowerStreak).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		const auto ranked = [&](std::optional<std::uint16_t> best,
								std::uint16_t marks) -> std::optional<std::uint16_t> {
			script::ScriptState s;
			script::Input in;
			in.towerBest = best;
			in.frontierMarks = marks;
			if (!script::start(s, one(file), {0, 0, 0}) || !script::step(s, commands, one(file), in) ||
				!s.contexts.empty()) {
				return std::nullopt;
			}
			return script::variable(s, 0x8004).value_or(0xFFFF);
		};
		constexpr std::uint16_t a = 1 << 13, b = 1 << 0, c = 1 << 1, d = 1 << 14, e = 1 << 2, f6 = 1 << 3;
		const std::array<std::tuple<std::uint16_t, std::uint16_t, std::uint16_t>, 14> cases{{
				{19, 0, 0}, {20, 0, 1}, {20, d, 4}, {20, a | b | c, 0}, {49, a, 0}, {50, a, 2}, {50, a | e, 5},
				{0xFFFF, a | e, 5}, {99, a | b, 0}, {100, a | b, 3}, {100, a | b | f6, 6}, {100, a | b | c | f6, 0},
				{100, a | b | d | e, 3}, {200, b | c, 1}}};
		for (const auto &[best, marks, want] : cases) {
			PT_CHECK(ranked(best, marks) == want);
		}
		PT_CHECK(!ranked(std::nullopt, 0));
	}
	// 803: 1 once 120 seconds have passed since a stamp of 0, at once (tools/harness/script_clock_passed.py); it fails
	// without the clock.
	{
		Builder f(1);
		f.entry(0);
		f.op(clockPassed).u16(0x8004).op(cmd::end);
		const Blob file = f.done();
		const auto passed = [&](std::optional<std::uint64_t> seconds) -> std::optional<std::uint16_t> {
			script::ScriptState s;
			script::Input in;
			in.clockSeconds = seconds;
			if (!script::start(s, one(file), {0, 0, 0}) || !script::step(s, commands, one(file), in) ||
				!s.contexts.empty()) {
				return std::nullopt;
			}
			return script::variable(s, 0x8004).value_or(0xFFFF);
		};
		PT_CHECK(passed(820584411) == 1 && passed(120) == 1 && passed(119) == 0 && passed(0) == 0);
		PT_CHECK(!passed(std::nullopt));
	}
	// 556 gives the Pokédex's gender page and goes on at once (tools/harness/script_dex_genders.py).
	{
		Builder f(1);
		f.entry(0);
		f.op(giveDexGenders).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), {}));
		PT_CHECK(s.contexts.empty() && s.dexGenders && script::load(script::save(s)) == s);
	}
	// 709 and 721 (tools/harness/script_frontier_clear.py): the records and bits each clears, going on at once; A 3,
	// and B past 1, are refused.
	{
		const auto cleared = [&](std::vector<std::uint16_t> ops) -> std::optional<script::FrontierClears> {
			Builder f(1);
			f.entry(0);
			f.op(ops[0]);
			for (std::size_t i = 1; i < ops.size(); ++i) {
				f.u16(ops[i]);
			}
			f.op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			PT_CHECK(script::setVariable(s, 0x8004, 2));
			if (!script::start(s, one(file), {0, 0, 0}) || !script::step(s, commands, one(file), {})) {
				return std::nullopt;
			}
			PT_CHECK(s.contexts.empty() && script::load(script::save(s)) == s);
			return s.frontierClears;
		};
		const auto records = [](std::vector<int> ids) {
			script::FrontierClears c;
			for (const int id : ids) {
				c.records[static_cast<std::size_t>(id / 8)] |= static_cast<std::uint8_t>(1 << id % 8);
			}
			return c;
		};
		auto factory = records({0x0B, 0x0D});
		factory.factory = 1;
		PT_CHECK(cleared({clearFactoryStreak, 0, 0}) == factory);
		factory = records({0x1F, 0x21});  // A 2 (in 0x8004), B 1: from 0x0A + 16 + 4
		factory.factory = 1 << 6;
		PT_CHECK(cleared({clearFactoryStreak, 0x8004, 1}) == factory);
		auto hall = records({0x2F});
		hall.hall = 2;
		PT_CHECK(cleared({clearHallStreak, 1}) == hall);
		PT_CHECK(!cleared({clearFactoryStreak, 3, 0}) && !cleared({clearFactoryStreak, 0, 2}));
		PT_CHECK(!cleared({clearHallStreak, 3}));
		// 725 and 732: the Castle's last streak and points made 0 and + 5 to + 7 made 1, the Arcade's last streak.
		auto castle = records({0x4F, 0x50});
		for (const int id : {0x53, 0x54, 0x55}) {
			castle.ones[static_cast<std::size_t>(id / 8)] |= static_cast<std::uint8_t>(1 << id % 8);
		}
		castle.castle = 2;
		PT_CHECK(cleared({clearCastleStreak, 1}) == castle);
		auto arcade = records({0x63});
		arcade.arcade = 4;
		PT_CHECK(cleared({clearArcadeStreak, 0x8004}) == arcade);
		PT_CHECK(!cleared({clearCastleStreak, 3}) && !cleared({clearArcadeStreak, 3}));
	}
	// 702: the cases tools/harness/script_stars.py ran, with the saved counts added; it fails without them.
	{
		auto stars = [&](std::vector<std::uint16_t> flags, std::optional<std::uint8_t> saved) -> std::optional<std::uint16_t> {
			Builder f(1);
			f.entry(0);
			f.op(countStars).u16(0x8004).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			for (const std::uint16_t n : flags) {
				PT_CHECK(script::setFlag(s, n, true));
			}
			PT_CHECK(script::start(s, one(file), {0, 0, 0}));
			script::Input in;
			in.savedStars = saved;
			if (!script::step(s, commands, one(file), in) || !s.contexts.empty()) {
				return std::nullopt;
			}
			return *script::variable(s, 0x8004);
		};
		PT_CHECK(stars({}, 0) == 0 && stars({0x964}, 0) == 1 && stars({0x964, 0x96A}, 0) == 2);
		for (std::uint16_t n = 0x968; n <= 0x96C; ++n) {
			PT_CHECK(stars({n}, 0) == 1);
		}
		PT_CHECK(stars({0x968, 0x96C}, 0) == 1 && stars({}, 1) == 1 && stars({0x964, 0x969}, 1) == 3);
		PT_CHECK(stars({0x964, 0x969}, 3) == 5 && !stars({}, std::nullopt) && !stars({}, 4));
	}
	// 568: the cases tools/harness/script_room.py ran.
	{
		auto room = [&](std::uint16_t kind, std::vector<std::pair<std::uint8_t, std::uint8_t>> entries,
						std::uint8_t kindByte = 0) -> std::optional<std::uint16_t> {
			Builder f(1);
			f.entry(0);
			f.op(recordRoom).u16(kind).u16(0x8004).op(cmd::end);
			const Blob file = f.done();
			script::ScriptState s;
			s.kindBytes.fill(kindByte);
			for (std::size_t i = 0; i < entries.size(); ++i) {
				s.group1[i].kind = entries[i].first;
				s.group1[i].count = entries[i].second;
			}
			PT_CHECK(script::setVariable(s, 0x8004, 0x77) && script::start(s, one(file), {0, 0, 0}));
			if (!script::step(s, commands, one(file), {})) {
				return std::nullopt;
			}
			PT_CHECK(s.contexts.empty());
			return *script::variable(s, 0x8004);
		};
		PT_CHECK(room(1, {}) == 1u && room(3, {}) == 1u);
		PT_CHECK(room(1, {{1, 0}}) == 0u && room(1, {{1, 1}}) == 0u && room(1, {{1, 3}}) == 1u);
		PT_CHECK(room(1, {{1, 1}, {5, 1}, {5, 1}, {5, 1}}) == 0u && room(1, {{1, 3}, {5, 1}, {5, 1}, {5, 1}}) == 1u);
		PT_CHECK(room(1, {{5, 1}, {5, 1}, {5, 1}, {5, 1}}) == 0u && room(1, {{5, 1}, {5, 1}, {5, 3}, {5, 1}}) == 1u);
		for (const std::uint16_t k : script::kGroup1Kinds) {
			PT_CHECK(room(k, {}, 0) == 0u && room(k, {}, 5) == 5u && room(k, {{static_cast<std::uint8_t>(k), 1}}, 5) == 0u);
		}
		PT_CHECK(!room(6, {}) && !room(9, {}) && room(9, {{9, 0}}) == 0u && !room(0, {}) && !room(20, {}));
	}
	// 674: 135 or 136 (a value) sets the section 12 mark; other values leave it.
	for (const auto &[v, marks] : {std::pair{135, true}, {136, true}, {0x4010, false}, {134, false}, {137, false}}) {
		Builder f(1);
		f.entry(0);
		f.op(markSection12).u16(static_cast<std::uint16_t>(v));
		f.op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x4010, 3) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty() && s.section12Mark == marks);
	}
	PT_CHECK(single(isPlate, 297, {}) == 0u && single(isPlate, 298, {}) == 1u && single(isPlate, 313, {}) == 1u &&
			 single(isPlate, 314, {}) == 0u);
	PT_CHECK(single(isMachine, 327, {}) == 0u && single(isMachine, 328, {}) == 1u && single(isMachine, 427, {}) == 1u &&
			 single(isMachine, 428, {}) == 0u);
}

void soundWaits() {
	const script::SoundOf soundOf = [](std::uint16_t n) -> rom::Result<std::optional<script::SoundLength>> {
		switch (n) {
		case 1: return script::SoundLength{4, 38};
		case 2: return script::SoundLength{3, 217};
		case 3: return script::SoundLength{3, std::nullopt};
		case 4: return script::SoundLength{2, 365};
		case 5: return std::unexpected(rom::Error{"a bad sequence"});
		case 6: return script::SoundLength{9, 1};
		case 8: return script::SoundLength{7, std::nullopt};
		default: return std::nullopt;
		}
	};
	const auto commands = script::Commands::engine();
	// The step at which the command after `ops` runs, or -1 after 2,000 steps; the error if one stops the script.
	const auto after = [&](auto &&ops, const script::Input &input, script::ScriptState s = {}) -> script::Result<int> {
		Builder b(1);
		b.entry(0);
		ops(b);
		b.op(setNumber).u16(0x8004).u16(1);
		b.op(cmd::end);
		const Blob f = b.done();
		PT_CHECK(script::start(s, one(f), {0, 0, 0}));
		for (int step = 0; step < 2000; ++step) {
			if (auto r = script::step(s, commands, one(f), input); !r) {
				return std::unexpected(r.error());
			}
			if (script::variable(s, 0x8004) == 1) {
				return step;
			}
		}
		return -1;
	};
	script::Input input;
	input.soundOf = soundOf;
	const auto playWait = [](std::uint16_t play, std::uint16_t wait) {
		return [=](Builder &b) { b.op(playSound).u16(play).op(waitSound).u16(wait); };
	};
	// Sound 1 lasts 38 + 2 updates from step 0, which leaves 36,414 cycles: quiet at step 13, on at step 15.
	PT_CHECK(after(playWait(1, 1), input) == 15);
	// A variable naming the sound waits as the number does.
	PT_CHECK(after([](Builder &b) { b.op(setNumber).u16(0x8005).u16(1).op(playSound).u16(1).op(waitSound).u16(0x8005); },
				   input) == 15);
	// Another player, or a number the archive does not have: on at step 3.
	PT_CHECK(after(playWait(1, 2), input) == 3);
	PT_CHECK(after(playWait(1, 7), input) == 3);
	// The clock's phase moves the end: sound 2 lasts 219 updates, quiet at step 69; 130,000 cycles on, at step 68.
	PT_CHECK(after(playWait(2, 2), input) == 71);
	script::ScriptState late;
	late.soundCycles = 130000;
	PT_CHECK(after(playWait(2, 2), input, late) == 70);
	// A sound that never ends holds 75.
	PT_CHECK(after(playWait(3, 3), input) == -1);
	// A sound started on the player by whoever else plays (the page turn's) holds 75 as well; started before the step,
	// it counts that step's 3 updates.
	script::ScriptState paged;
	PT_CHECK(script::startSound(paged, script::SoundLength{4, 38}));
	PT_CHECK(after([](Builder &b) { b.op(waitSound).u16(1); }, input, paged) == 14);
	PT_CHECK(!script::startSound(paged, script::SoundLength{8, 1}));
	// 87 plays a sound only on player 7, its number never a variable, and goes on at once; with no lengths it fails
	// (tools/harness/script_loop.py).
	for (const std::uint16_t n : std::array<std::uint16_t, 4>{8, 1, 99, 0x8004}) {
		Builder b(1);
		b.entry(0);
		b.op(setNumber).u16(0x8004).u16(8).op(playOnPlayer7).u16(n).op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}) && script::step(s, commands, one(f), input) && s.contexts.empty());
		const bool quiet = std::ranges::all_of(s.playing, [](std::uint32_t p) { return p == 0; }) && s.sounds.empty();
		PT_CHECK(n == 8 ? s.playing[7] == script::kEndless && s.sounds.size() == 1 && s.sounds[0] == 8 : quiet);
		script::ScriptState bare;
		PT_CHECK(script::start(bare, one(f), {0, 0, 0}) && !script::step(bare, commands, one(f), {}));
	}
	// 408 puts the species of the party member a variable names in a variable, 0 for an egg; a number in the
	// variable's place, a member past the party or no party stops the script. 286 puts the regional seen count
	// (tools/harness/script_party_dex.py).
	{
		const auto ran = [&](std::uint16_t index, std::optional<std::vector<std::uint16_t>> party) {
			Builder b(1);
			b.entry(0);
			b.op(setNumber).u16(0x8000).u16(1).op(partyMemberSpecies).u16(index).u16(0x8001);
			b.op(regionalSeenCount).u16(0x8002).op(cmd::end);
			const Blob f = b.done();
			script::Input in;
			in.partySpecies = std::move(party);
			in.regionalSeen = 7;
			script::ScriptState s;
			const bool ok = script::start(s, one(f), {0, 0, 0}) && script::step(s, commands, one(f), in).has_value();
			return ok ? std::optional{std::pair{*script::variable(s, 0x8001), *script::variable(s, 0x8002)}} : std::nullopt;
		};
		const std::vector<std::uint16_t> two{387, 390}, egg{387, 0};
		PT_CHECK((ran(0x8000, two) == std::pair<std::uint16_t, std::uint16_t>{390, 7}));
		PT_CHECK((ran(0x8000, egg) == std::pair<std::uint16_t, std::uint16_t>{0, 7}));
		PT_CHECK(!ran(1, two) && !ran(0x8000, std::vector<std::uint16_t>{387}) && !ran(0x8000, std::nullopt));
	}
	// 213 puts a value, a number or a variable's, in a buffer as a number (tools/harness/script_number.py).
	{
		Builder b(1);
		b.entry(0);
		b.op(setNumber).u16(0x800C).u16(123).op(bufferNumber).u8(1).u16(0x800C).op(bufferNumber).u8(2).u16(5);
		b.op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}) && script::step(s, commands, one(f), input) && s.contexts.empty());
		PT_CHECK(s.buffers[1] == script::Text::Number && s.bufferValues[1] == 123);
		PT_CHECK(s.buffers[2] == script::Text::Number && s.bufferValues[2] == 5);
		PT_CHECK(script::load(script::save(s)) == s);
	}
	// 154 gives the lowest slot whose Pokémon, not an egg, knows the move (a value or a variable), or 6; 214 names a
	// member; 197 shows the cut-in, asks for its cry 73 frames in and holds the script 122 frames
	// (tools/harness/script_fieldmove.py).
	{
		Builder b(1);
		b.entry(0);
		b.op(memberWithMove).u16(0x8000).u16(33).op(setNumber).u16(0x8004).u16(110);
		b.op(memberWithMove).u16(0x8001).u16(0x8004).op(memberWithMove).u16(0x8002).u16(15);
		b.op(bufferMemberName).u8(1).u16(0x8001).op(cutIn).u16(0x8001).op(cmd::end);
		const Blob f = b.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{0, 387, 390};
		in.partyMoves = std::vector<std::array<std::uint16_t, 4>>{{33, 0, 0, 0}, {33, 45, 0, 0}, {110, 0, 0, 0}};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}));
		int frames = 0;
		bool cried = false;
		while (!s.contexts.empty() && frames < 200 && script::step(s, commands, one(f), in)) {
			++frames;
			if (!cried && !s.cries.empty()) {
				cried = true;
				PT_CHECK(frames == 1 + script::kCutInCryFrame && s.cries == std::vector<std::uint16_t>{390});
			}
			if (frames == 1) {
				PT_CHECK(s.cutIn == (script::CutIn{2, 390, 0}) && script::load(script::save(s)) == s);
			}
		}
		PT_CHECK(cried && frames == 1 + script::kCutInFrames && s.contexts.empty() && !s.cutIn);
		PT_CHECK(*script::variable(s, 0x8000) == 1 && *script::variable(s, 0x8001) == 2 && *script::variable(s, 0x8002) == 6);
		PT_CHECK(s.buffers[1] == script::Text::MemberName && s.bufferValues[1] == 2);
		const auto fails = [&](std::uint16_t command, bool moves) {
			Builder e(1);
			e.entry(0);
			e.op(command);
			if (command == bufferMemberName) {
				e.u8(0);
			} else if (command == memberWithMove) {
				e.u16(0x8000);
			}
			e.u16(command == memberWithMove ? 33 : 3).op(cmd::end);
			const Blob g = e.done();
			script::Input i2 = in;
			if (!moves) {
				i2.partyMoves.reset();
			}
			script::ScriptState t;
			return script::start(t, one(g), {0, 0, 0}) && !script::step(t, commands, one(g), i2);
		};
		PT_CHECK(fails(bufferMemberName, true) && fails(cutIn, true) && fails(memberWithMove, false) && !fails(memberWithMove, true));
	}
	// 463-465 set, clear or read one flag each by a mode byte; 352 reads flag 0x961 and 353 sets it
	// (tools/harness/script_moveflags.py); 358 and 359 do the same with flag 0x964 (script_flag964.py).
	{
		Builder b(1);
		b.entry(0);
		b.op(strengthFlag).u8(1).op(flashFlag).u8(1).op(flashFlag).u8(0).op(defogFlag).u8(1);
		b.op(strengthFlag).u8(2).u16(0x8000).op(flashFlag).u8(2).u16(0x8001).op(defogFlag).u8(2).u16(0x8002);
		b.op(readCompanion).u16(0x8003).op(setCompanion).op(readCompanion).u16(0x8004);
		b.op(readFame).u16(0x8005).op(setFame).op(readFame).u16(0x8006).op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}) && script::step(s, commands, one(f), input) && s.contexts.empty());
		PT_CHECK(*script::flag(s, 0x962) && !*script::flag(s, 0x97A) && *script::flag(s, 0x97B) && *script::flag(s, 0x961));
		PT_CHECK(*script::variable(s, 0x8000) == 1 && *script::variable(s, 0x8001) == 0 && *script::variable(s, 0x8002) == 1);
		PT_CHECK(*script::variable(s, 0x8003) == 0 && *script::variable(s, 0x8004) == 1);
		PT_CHECK(*script::variable(s, 0x8005) == 0 && *script::variable(s, 0x8006) == 1 && *script::flag(s, 0x964));
		PT_CHECK(!*script::flag(s, 0x963) && !*script::flag(s, 0x965));
		Builder e(1);
		e.entry(0);
		e.op(strengthFlag).u8(3).op(cmd::end);
		const Blob g = e.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(g), {0, 0, 0}) && !script::step(t, commands, one(g), input));
	}
	// 192 starts the cut-in 2 frames in (its cry at 75), asks the field for the surf at 125 and holds the script 143
	// frames (tools/harness/script_surf.py).
	{
		Builder b(1);
		b.entry(0);
		b.op(setNumber).u16(0x8000).u16(1).op(surf).u16(0x8000).op(cmd::end);
		const Blob f = b.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387, 390};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}));
		int frames = 0, cutInAt = 0, criedAt = 0, askedAt = 0;
		while (!s.contexts.empty() && frames < 200 && script::step(s, commands, one(f), in)) {
			if (frames == 0) {
				PT_CHECK(s.mount == (script::Mount{1, 390, 0}) && script::load(script::save(s)) == s);
			}
			cutInAt = cutInAt == 0 && s.cutIn ? frames : cutInAt;
			criedAt = criedAt == 0 && !s.cries.empty() ? frames : criedAt;
			if (askedAt == 0 && s.surfAsked) {
				askedAt = frames;
				s.surfAsked = false;  // as the field takes it
			}
			++frames;
		}
		PT_CHECK(cutInAt == 2 && criedAt == 75 && askedAt == 125 && frames == 1 + script::kMountFrames && !s.mount);
		PT_CHECK(s.cries == std::vector<std::uint16_t>{390});
		Builder e(1);
		e.entry(0);
		e.op(surf).u16(2).op(cmd::end);
		const Blob g = e.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(g), {0, 0, 0}) && !script::step(t, commands, one(g), in));
	}
	// 195 and 196 ask the field to clear the weather and go on the next frame (game-scripts.md, Commands 195 and 196).
	for (const std::uint16_t command : {flash, defog}) {
		Builder b(1);
		b.entry(0);
		b.op(command).op(setNumber).u16(0x8000).u16(1).op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}) && script::step(s, commands, one(f), input));
		PT_CHECK(s.clearWeather && *script::variable(s, 0x8000) == 0 && script::load(script::save(s)) == s);
		PT_CHECK(script::step(s, commands, one(f), input) && *script::variable(s, 0x8000) == 1 && s.contexts.empty());
	}
	// 191 starts the cut-in 2 frames in, asks the field for the climb at 125, and holds the script until the field drops
	// the mount (tools/harness/field_climb.py).
	{
		Builder b(1);
		b.entry(0);
		b.op(rockClimb).u16(0).op(cmd::end);
		const Blob f = b.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}));
		int frames = 0, askedAt = 0;
		while (!s.contexts.empty() && frames < 400 && script::step(s, commands, one(f), in)) {
			if (frames == 0)
				PT_CHECK(s.mount == (script::Mount{0, 387, 0, script::MountKind::Climb}) && script::load(script::save(s)) == s);
			if (askedAt == 0 && s.climbAsked) {
				askedAt = frames;
				s.climbAsked = false;
			}
			if (frames == 200)
				s.mount.reset();  // as the field does at the last tile
			++frames;
		}
		PT_CHECK(askedAt == 125 && frames == 202 && !s.surfAsked && !s.waterfallAsked);
	}
	// 193 starts the cut-in 2 frames in, and at 316 asks the field to carry the player and goes on
	// (tools/harness/field_climb.py).
	{
		Builder b(1);
		b.entry(0);
		b.op(waterfall).u16(0).op(cmd::end);
		const Blob f = b.done();
		script::Input in;
		in.partySpecies = std::vector<std::uint16_t>{387};
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}));
		int frames = 0, cutInAt = 0, criedAt = 0, askedAt = 0;
		while (!s.contexts.empty() && frames < 400 && script::step(s, commands, one(f), in)) {
			if (frames == 0) {
				PT_CHECK(s.mount == (script::Mount{0, 387, 0, script::MountKind::Waterfall}));
				PT_CHECK(script::load(script::save(s)) == s);
			}
			cutInAt = cutInAt == 0 && s.cutIn ? frames : cutInAt;
			criedAt = criedAt == 0 && !s.cries.empty() ? frames : criedAt;
			PT_CHECK(!s.surfAsked);
			if (askedAt == 0 && s.waterfallAsked) {
				askedAt = frames;
				s.waterfallAsked = false;  // as the field takes it
			}
			++frames;
		}
		PT_CHECK(cutInAt == 2 && criedAt == 75 && askedAt == 316 && frames == 1 + script::kWaterfallFrames && !s.mount);
		Builder e(1);
		e.entry(0);
		e.op(waterfall).u16(1).op(cmd::end);
		const Blob g = e.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(g), {0, 0, 0}) && !script::step(t, commands, one(g), in));
	}
	// 670 sets its variable to 0, goes on the next frame, and sets it to 1 92 frames after it
	// (tools/harness/script_break.py).
	{
		Builder b(1);
		b.entry(0);
		b.op(setNumber).u16(0x8005).u16(5).op(startBreak).u16(1).u16(0x8005).op(setNumber).u16(0x8006).u16(1).op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}) && script::step(s, commands, one(f), input));
		PT_CHECK(*script::variable(s, 0x8005) == 0 && *script::variable(s, 0x8006) == 0 &&
				 s.breakEffect == (script::Break{1, 0x8005, 0}) && script::load(script::save(s)) == s);
		PT_CHECK(script::step(s, commands, one(f), input) && *script::variable(s, 0x8006) == 1 && s.contexts.empty());
		for (int k = 2; k < script::kBreakFrames; ++k) {
			PT_CHECK(script::step(s, commands, one(f), input));
		}
		PT_CHECK(*script::variable(s, 0x8005) == 0 && s.breakEffect);
		PT_CHECK(script::step(s, commands, one(f), input) && *script::variable(s, 0x8005) == 1 && !s.breakEffect);
		Builder e(1);
		e.entry(0);
		e.op(startBreak).u16(3).u16(0x8005).op(cmd::end);
		const Blob g = e.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(g), {0, 0, 0}) && !script::step(t, commands, one(g), input));
	}
	// 375 gives the party's size, eggs counted (tools/harness/script_watch.py).
	{
		Builder b(1);
		b.entry(0);
		b.op(partyCount).u16(0x4000).op(cmd::end);
		const Blob f = b.done();
		const auto count = [&](std::optional<std::vector<std::uint16_t>> party) -> std::optional<std::uint16_t> {
			script::Input in;
			in.partySpecies = std::move(party);
			script::ScriptState s;
			if (!script::start(s, one(f), {0, 0, 0}) || !script::step(s, commands, one(f), in)) {
				return std::nullopt;
			}
			return *script::variable(s, 0x4000);
		};
		PT_CHECK(count(std::vector<std::uint16_t>{}) == 0 && count(std::vector<std::uint16_t>{387, 0}) == 2);
		PT_CHECK(!count(std::nullopt));
	}
	// 305 gives the Pokétch and holds its script 18 frames; 306 reads it. 307 adds an app (a value or a variable),
	// once, app 3 also setting bit 1; 308 reads one. A new game has app 0 (tools/harness/script_watch.py).
	{
		Builder b(1);
		b.entry(0);
		b.op(hasWatch).u16(0x8000).op(giveWatch).op(hasWatch).u16(0x8001);
		b.op(setNumber).u16(0x8004).u16(4).op(addWatchApp).u16(3).op(addWatchApp).u16(0x8004).op(addWatchApp).u16(3);
		b.op(hasWatchApp).u16(0).u16(0x8002).op(hasWatchApp).u16(0x8004).u16(0x8003).op(hasWatchApp).u16(2).u16(0x8005);
		b.op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		PT_CHECK(s.watch == 0 && s.watchApps == 1);
		PT_CHECK(script::start(s, one(f), {0, 0, 0}));
		int frames = 0;
		while (!s.contexts.empty() && frames < 40 && script::step(s, commands, one(f), input)) {
			++frames;
		}
		PT_CHECK(frames == 1 + script::kWatchFrames && s.contexts.empty());
		PT_CHECK(*script::variable(s, 0x8000) == 0 && *script::variable(s, 0x8001) == 1);
		PT_CHECK(*script::variable(s, 0x8002) == 1 && *script::variable(s, 0x8003) == 1 && *script::variable(s, 0x8005) == 0);
		PT_CHECK(s.watch == 3 && s.watchApps == 0b11001);
		PT_CHECK(script::load(script::save(s)) == s);
		const auto fails = [&](std::uint16_t command, std::uint16_t operand) {
			Builder e(1);
			e.entry(0);
			e.op(command);
			if (command == hasWatchApp) {
				e.u16(operand).u16(0x8000);
			} else if (command == addWatchApp) {
				e.u16(operand);
			}
			e.op(cmd::end);
			const Blob g = e.done();
			script::ScriptState t;
			t.watch = 1;
			return script::start(t, one(g), {0, 0, 0}) && !script::step(t, commands, one(g), input);
		};
		PT_CHECK(fails(addWatchApp, 25) && fails(hasWatchApp, 25) && fails(giveWatch, 0) && !fails(addWatchApp, 24));
	}
	// 80: the music's player plays the sequence as written, not a variable's value, and the script goes on; a sound
	// on another player, or none, stops the script (tools/harness/script_music.py).
	for (const std::uint16_t n : std::array<std::uint16_t, 5>{9, 0x8004, 8, 2, 77}) {
		const script::SoundOf withMusic = [&](std::uint16_t k) -> rom::Result<std::optional<script::SoundLength>> {
			if (k == 9 || k == 0x8004) {
				return script::SoundLength{1, std::nullopt};
			}
			return soundOf(k);
		};
		script::Input in = input;
		in.soundOf = withMusic;
		Builder b(1);
		b.entry(0);
		b.op(setNumber).u16(0x8004).u16(9).op(playMusic).u16(n).op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		const bool ran = script::start(s, one(f), {0, 0, 0}) && script::step(s, commands, one(f), in).has_value();
		PT_CHECK(n == 9 || n == 0x8004 ? ran && s.contexts.empty() && s.music == n : !ran && !s.music);
	}
	// 84 and 85: the step after them is not a tick, as in the house (tools/harness/script_fade.py); the script goes
	// on 2 steps after the fade's last tick, which lowers `left` every other step; a second fade starts on a tick.
	{
		script::ScriptState onTick;
		onTick.soundTick = true;
		PT_CHECK(after([](Builder &b) { b.op(fadeMusic).u16(0).u16(30); }, {}, onTick) == 61);
		PT_CHECK(after([](Builder &b) { b.op(fadeMusic).u16(0).u16(1); }, {}, onTick) == 3);
		PT_CHECK(after([](Builder &b) { b.op(fadeMusic).u16(0).u16(2).op(unfadeMusic).u16(2); }, {}, onTick) == 11);
		PT_CHECK(after([](Builder &b) { b.op(fadeMusic).u16(0).u16(3).op(unfadeMusic).u16(3); }, {}, onTick) == 15);
		PT_CHECK(!after([](Builder &b) { b.op(fadeMusic).u16(128).u16(3); }, {}, onTick));
		script::ScriptState half;
		half.musicVolume = {127, 0, 30, 15};
		PT_CHECK(script::volumeNow(half.musicVolume) == 63 && script::load(script::save(half)) == half);
		PT_CHECK(script::volumeNow(script::VolumeFade{}) == 127);
		half.musicVolume.left = 31;
		PT_CHECK(!script::load(script::save(half)));
		// 82 starts the music again at full volume and goes on at once, a running countdown kept
		// (tools/harness/script_restart.py).
		Builder b(1);
		b.entry(0);
		b.op(stopMusic).u16(0).op(fadeMusic).u16(0).u16(4).op(restartMusic).op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		s.musicStarts = 255;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}) && script::step(s, commands, one(f), {}) && s.contexts.size() == 1);
		while (!s.contexts.empty()) {
			PT_CHECK(script::step(s, commands, one(f), {}));
		}
		PT_CHECK(!s.musicStopped && s.musicStarts == 0 && script::volumeNow(s.musicVolume) == 127);
		PT_CHECK(script::load(script::save(s)) == s);
		script::ScriptState fading;
		fading.musicVolume = {127, 0, 30, 15};
		Builder c(1);
		c.entry(0);
		c.op(restartMusic).op(cmd::end);
		const Blob g = c.done();
		PT_CHECK(script::start(fading, one(g), {0, 0, 0}) && script::step(fading, commands, one(g), {}));
		PT_CHECK(fading.musicVolume.left == 14 && script::volumeNow(fading.musicVolume) == 127);
	}
	// Jingle 4 lasts 365 + 2 updates: player 2 is quiet at step 115, the script on at 147; with no 78, at 3.
	const auto jingle = [](Builder &b) { b.op(playJingle).u16(4).op(waitJingle); };
	PT_CHECK(after(jingle, input) == 147);
	// 78 pauses the field music; it goes on in the step 79 lets the script go, and not a step before.
	{
		Builder b(1);
		b.entry(0);
		b.op(playJingle).u16(4).op(waitJingle).op(setNumber).u16(0x8004).u16(1).op(cmd::end);
		const Blob f = b.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(f), {0, 0, 0}));
		std::vector<int> paused;
		for (int step = 0; step < 150; ++step) {
			PT_CHECK(script::step(s, commands, one(f), input));
			if (s.musicPaused) {
				paused.push_back(step);
			}
		}
		PT_CHECK(paused.size() == 147 && paused.front() == 0 && paused.back() == 146);
	}
	PT_CHECK(after([](Builder &b) { b.op(waitJingle); }, input) == 3);
	// A jingle over before 79 still leaves its countdown: 3 + 30 steps.
	script::ScriptState done;
	done.jingleWait = script::kJingleCountdown;
	PT_CHECK(after([](Builder &b) { b.op(waitJingle); }, input, done) == 33);
	// 76 starts the species' cry on player 0 and 77 waits for it as 75 does; with none playing, on at step 3.
	input.cryOf = [](std::uint16_t species) -> rom::Result<std::optional<script::SoundLength>> {
		if (species == 9)
			return std::unexpected(rom::Error{"a bad wave"});
		return script::SoundLength{script::kCryPlayer, 38};
	};
	const auto cry = [](Builder &b) { b.op(playCry).u16(25).u16(0).op(waitCry); };
	PT_CHECK(after(cry, input) == 15);
	PT_CHECK(after([](Builder &b) { b.op(waitCry); }, input) == 3);
	PT_CHECK(!after([](Builder &b) { b.op(playCry).u16(9).u16(0); }, input));
	PT_CHECK(!after([](Builder &b) { b.op(waitCry); }, script::Input{}));
	PT_CHECK(after([](Builder &b) { b.op(playCry).u16(25).u16(0); }, script::Input{}) == 0);
	// Errors: no lengths given, a sequence that cannot be read, a player past the last, a jingle that does not exist.
	PT_CHECK(!after(playWait(1, 1), script::Input{}));
	PT_CHECK(after([](Builder &b) { b.op(playSound).u16(1); }, script::Input{}) == 0);
	PT_CHECK(!after(playWait(5, 1), input));
	PT_CHECK(!after(playWait(6, 1), input));
	PT_CHECK(!after([](Builder &b) { b.op(playJingle).u16(7); }, input));
	PT_CHECK(!after([](Builder &b) { b.op(playJingle).u16(1); }, script::Input{}));
}

// The shops' items from synthetic ARM9 code: 327 by the badge count, 328 by formats::item::readMartList; refusals
// for bad tables and lists.
void shopLists() {
	constexpr std::uint32_t base = 0x02000000;
	std::vector<std::uint8_t> code(formats::item::kMartLists.offset + 4 * formats::item::martListCount + 0x100, 0);
	const auto put16 = [&](std::uint32_t address, std::uint16_t v) {
		code[address - base] = static_cast<std::uint8_t>(v);
		code[address - base + 1] = static_cast<std::uint8_t>(v >> 8);
	};
	const auto put32 = [&](std::uint32_t address, std::uint32_t v) {
		put16(address, static_cast<std::uint16_t>(v));
		put16(address + 2, static_cast<std::uint16_t>(v >> 16));
	};
	for (std::uint16_t i = 0; i < script::kBadgeMartPairs; ++i) {
		put16(base + script::kBadgeMart.offset + 4 * i, static_cast<std::uint16_t>(100 + i));
		put16(base + script::kBadgeMart.offset + 4 * i + 2, static_cast<std::uint16_t>(1 + i % 6));
	}
	const auto badges = [&](std::uint8_t b) { return script::shopItems(code, base, script::Shop{true, 0}, b); };
	PT_CHECK(badges(0) == std::vector<std::uint16_t>({100, 106, 112, 118}));
	PT_CHECK(badges(0b1) && badges(0b1)->size() == 7 && badges(0b10000001) == *badges(0b11));
	PT_CHECK(badges(0xFF) && badges(0xFF)->size() == script::kBadgeMartPairs);
	const std::uint32_t list = 0x02001000;
	put32(base + formats::item::kMartLists.offset + 4 * 3, list);
	put16(list, 17);
	put16(list + 2, 4);
	put16(list + 4, 0xFFFF);
	const auto fixed = [&](std::uint16_t k) { return script::shopItems(code, base, script::Shop{false, k}, 0); };
	PT_CHECK(fixed(3) == std::vector<std::uint16_t>({17, 4}));
	PT_CHECK(!fixed(20));
	PT_CHECK(!fixed(0));  // its word is 0, below the code
	put32(base + formats::item::kMartLists.offset + 4 * 4, base + static_cast<std::uint32_t>(code.size()) - 2);
	PT_CHECK(!fixed(4));  // no end before the code ends
	put32(base + formats::item::kMartLists.offset + 4 * 5, 0xFFFFFFF0u);
	PT_CHECK(!fixed(5));
	const std::uint32_t endless = 0x02002000;
	put32(base + formats::item::kMartLists.offset + 4 * 6, endless);
	for (std::uint32_t i = 0; i <= formats::item::martListLimit; ++i) {
		put16(endless + 2 * i, 1);
	}
	PT_CHECK(!fixed(6));
	const std::span<const std::uint8_t> cut(code.data(), formats::item::kMartLists.offset);
	PT_CHECK(!script::shopItems(cut, base, script::Shop{false, 3}, 0));
	PT_CHECK(!script::shopItems(std::span<const std::uint8_t>(code.data(), 16), base, script::Shop{true, 0}, 0));
}

// The SAVE script's commands (tools/harness/script_savequery.py, script_saveinfo.py, script_save.py).
void saveScript() {
	constexpr std::uint16_t saveStatus = 300, writeSave = 301, showClock = 397, hideClock = 398, giveReply = 399,
							pause = 400, wearSavingLook = 600, dropSavingLook = 601, showSaveInfo = 705,
							hideSaveInfo = 706, setNumber = 40;
	const auto commands = script::Commands::engine();
	// The steps after the one that runs the first command until 0x4000 is set, or -1 if it is not by 100.
	const auto after = [&commands](const Blob &file, script::ScriptState &s, const auto &input) {
		for (int i = 0; i <= 100; ++i) {
			if (!script::step(s, commands, one(file), input(i))) {
				return -2;
			}
			if (script::variable(s, 0x4000) == 1) {
				return i;
			}
		}
		return -1;
	};
	const auto pausing = [](std::uint16_t n) {
		Builder f(1);
		f.entry(0);
		f.op(pause).u16(n).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		return f.done();
	};
	{
		const Blob file = pausing(3);
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(after(file, s, [](int) { return script::Input{}; }) == 7);
	}
	for (const auto &[at, key, want] : {std::tuple{9, script::pad::a, 11}, {10, script::pad::a, 13},
			 {11, script::pad::a, 13}, {10, script::pad::b, 13}, {10, script::pad::x, 61}}) {
		const Blob file = pausing(30);
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		const auto pressing = [at, key](int i) {
			script::Input in;
			if (i == at) {
				in.pressed = key;
				in.press = key == script::pad::a;
			}
			return in;
		};
		PT_CHECK(after(file, s, pressing) == want);
		if (at == 10 && key == script::pad::b) {
			script::ScriptState t;
			PT_CHECK(script::start(t, one(file), {0, 0, 0}) && script::step(t, commands, one(file), {}));
			PT_CHECK(t.contexts.at(0).until == script::Until::Timer && script::load(script::save(t)) == t);
		}
	}
	{
		const Blob file = pausing(0);
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && !script::step(s, commands, one(file), {}));
	}
	// 300 answers in its own step; with no save given it fails.
	{
		Builder f(1);
		f.entry(0);
		f.op(saveStatus).u16(0x8004).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		script::Input in;
		in.saveStatus = 2;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}) && script::step(s, commands, one(file), in));
		PT_CHECK(script::variable(s, 0x8004) == 2 && script::variable(s, 0x4000) == 1);
		script::ScriptState t;
		PT_CHECK(script::start(t, one(file), {0, 0, 0}) && !script::step(t, commands, one(file), {}));
	}
	// 301 waits for whoever saves, then writes 1 if the game was written and 0 if not.
	for (const bool written : {true, false}) {
		Builder f(1);
		f.entry(0);
		f.op(writeSave).u16(0x8004).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 7) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.saveAsked && !s.saveWritten);
		PT_CHECK(script::step(s, commands, one(file), {}) && script::variable(s, 0x4000) == 0);
		PT_CHECK(script::load(script::save(s)) == s);
		s.saveAsked = false;
		s.saveWritten = written;
		PT_CHECK(script::step(s, commands, one(file), {}) && script::variable(s, 0x4000) == 1);
		PT_CHECK(script::variable(s, 0x8004) == (written ? 1 : 0));
	}
	// 705 holds 5 frames and 706 none; 397 and 600-601 one frame each, 398 none; 399 writes only a given reply word.
	{
		Builder f(1);
		f.entry(0);
		f.op(showSaveInfo).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		PT_CHECK(script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(after(file, s, [](int) { return script::Input{}; }) == 5 && s.saveInfo);
	}
	{
		Builder f(1);
		f.entry(0);
		f.op(showClock).op(wearSavingLook).op(giveReply).u16(0x8005).op(hideSaveInfo).op(dropSavingLook);
		f.op(hideClock).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		s.saveInfo = true;
		s.windowOpen = true;
		s.reply = 0;
		PT_CHECK(script::setVariable(s, 0x8005, 1) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.saveClock && !s.savingLook);
		PT_CHECK(script::step(s, commands, one(file), {}) && s.savingLook && s.reply == 0);
		PT_CHECK(script::load(script::save(s)) == s);
		PT_CHECK(script::step(s, commands, one(file), {}) && s.reply == 1 && !s.saveInfo && !s.savingLook);
		PT_CHECK(s.saveClock && !s.contexts.empty());
		PT_CHECK(script::step(s, commands, one(file), {}) && !s.saveClock && s.contexts.empty());
		Builder g(1);
		g.entry(0);
		g.op(giveReply).u16(5).op(showClock).op(cmd::end);
		const Blob bare = g.done();
		script::ScriptState t;
		PT_CHECK(script::start(t, one(bare), {0, 0, 0}) && !script::step(t, commands, one(bare), {}) && !t.reply);
	}
}

// 557: mode 1 sets section 7's mark and the profile's bit, mode 2 reads the mark, another mode writes 0 and nothing
// else; each goes on in its step (tools/harness/script_section7.py).
void section7Marks() {
	const auto commands = script::Commands::engine();
	constexpr std::uint16_t mark = 557, setNumber = 40;
	for (const auto &[mode, before, want, marked] : {std::tuple{2, 0, 0, false}, {2, 5, 5, false}, {1, 0, 0, true},
			 {3, 5, 0, false}}) {
		Builder f(1);
		f.entry(0);
		f.op(mark).u8(static_cast<std::uint8_t>(mode)).u16(0x8004).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
		const Blob file = f.done();
		script::ScriptState s;
		s.section7Mark = static_cast<std::uint8_t>(before);
		PT_CHECK(script::setVariable(s, 0x8004, 0x77) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty() && script::variable(s, 0x4000) == 1);
		PT_CHECK(script::variable(s, 0x8004) == want && s.profileMark == marked);
		PT_CHECK(s.section7Mark == (marked ? 1 : before));
		PT_CHECK(script::load(script::save(s)) == s);
	}
}

// 360 sets a door up by its tag where the field finds one; 363 and 364 open and close it with its model's sound, 361
// waits doorFrames for the animation, 362 frees it; a tag no door has fails (tools/harness/script_door.py).
void doors() {
	const auto commands = script::Commands::engine();
	constexpr std::uint16_t setUpDoor = 360, waitDoor = 361, freeDoor = 362, openDoor = 363, closeDoor = 364,
							setNumber = 40;
	script::Input in;
	std::uint16_t model = 66;
	in.doorAt = [&model](std::uint16_t x, std::uint16_t z) -> std::optional<std::uint16_t> {
		if (x == 105 && z == 875) {
			return model;
		}
		return std::nullopt;
	};
	const auto tag = [](Builder &f, std::uint16_t command) { f.op(command).u8(77); };
	Builder f(1);
	f.entry(0);
	f.op(setUpDoor).u16(3).u16(27).u16(0x8004).u16(11).u8(77);
	tag(f, openDoor);
	tag(f, waitDoor);
	f.op(setNumber).u16(0x4000).u16(1);
	tag(f, closeDoor);
	tag(f, waitDoor);
	tag(f, freeDoor);
	f.op(setNumber).u16(0x4000).u16(2).op(cmd::end);
	const Blob file = f.done();
	for (const std::uint16_t m : {std::uint16_t{66}, std::uint16_t{70}}) {
		model = m;
		script::ScriptState s;
		PT_CHECK(script::setVariable(s, 0x8004, 9) && script::start(s, one(file), {0, 0, 0}));
		PT_CHECK(script::step(s, commands, one(file), in) && s.doors.size() == 1);
		PT_CHECK((s.doors[0] == script::Door{77, 105, 875, m, 0, 0}));
		PT_CHECK((s.sounds == std::vector<std::uint16_t>{static_cast<std::uint16_t>(m == 66 ? 1541 : 1544)}));
		PT_CHECK(script::load(script::save(s)) == s);
		int steps = 0;
		while (script::variable(s, 0x4000) == 0 && steps < 40) {
			PT_CHECK(script::step(s, commands, one(file), in));
			++steps;
		}
		PT_CHECK(steps == script::kDoorFrames && s.doors.at(0).animation == 1);
		PT_CHECK(s.sounds.size() == (m == 66 ? 2u : 1u));
		steps = 0;
		while (script::variable(s, 0x4000) == 1 && steps < 40) {
			PT_CHECK(script::step(s, commands, one(file), in));
			++steps;
		}
		PT_CHECK(steps == script::kDoorFrames && s.doors.empty() && s.contexts.empty());
	}
	// No door near: nothing is set up, and a later 363 fails; no field: 360 fails; tag 0 fails.
	Builder g(1);
	g.entry(0);
	g.op(setUpDoor).u16(3).u16(27).u16(20).u16(20).u8(77);
	tag(g, openDoor);
	g.op(cmd::end);
	const Blob far = g.done();
	script::ScriptState t;
	PT_CHECK(script::start(t, one(far), {0, 0, 0}) && !script::step(t, commands, one(far), in) && t.doors.empty());
	script::ScriptState u;
	PT_CHECK(script::start(u, one(far), {0, 0, 0}) && !script::step(u, commands, one(far), {}));
	Builder h(1);
	h.entry(0);
	h.op(setUpDoor).u16(3).u16(27).u16(9).u16(11).u8(0).op(cmd::end);
	const Blob zero = h.done();
	script::ScriptState v;
	PT_CHECK(script::start(v, one(zero), {0, 0, 0}) && !script::step(v, commands, one(zero), in));
}

// 346 gives the running shoes and 345 reads them; 643 asks for a sequence's player's volume, at most 127; each goes
// on in its step (tools/harness/script_shoes.py, script_volume.py).
void shoesAndVolume() {
	const auto commands = script::Commands::engine();
	constexpr std::uint16_t readShoes = 345, giveShoes = 346, setVolume = 643, setNumber = 40;
	Builder f(1);
	f.entry(0);
	f.op(readShoes).u16(0x8004).op(giveShoes).op(readShoes).u16(0x8005).op(setVolume).u16(0x8006).u16(200);
	f.op(setVolume).u16(1030).u16(50).op(setNumber).u16(0x4000).u16(1).op(cmd::end);
	const Blob file = f.done();
	script::ScriptState s;
	PT_CHECK(script::setVariable(s, 0x8006, 1004) && script::start(s, one(file), {0, 0, 0}));
	Builder g(1);
	g.entry(0);
	g.op(readShoes).u16(0x8004).op(giveShoes).op(readShoes).u16(0x8005).op(setVolume).u16(0x8006).u16(200);
	g.op(cmd::end);
	const Blob first = g.done();
	script::ScriptState t;
	PT_CHECK(script::setVariable(t, 0x8006, 1004) && script::start(t, one(first), {0, 0, 0}));
	PT_CHECK(script::step(t, commands, one(first), {}) && t.contexts.empty() && t.runningShoes);
	PT_CHECK(script::variable(t, 0x8004) == 0 && script::variable(t, 0x8005) == 1);
	PT_CHECK((t.sequenceVolume == script::SequenceVolume{1004, 127}));
	PT_CHECK(script::load(script::save(t)) == t);
	PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty() && script::variable(s, 0x4000) == 1);
	PT_CHECK((s.sequenceVolume == script::SequenceVolume{1030, 50}));
}

// 343 before and after 344, as dex_records.py ran them.
void dexGiven() {
	const auto commands = script::Commands::engine();
	constexpr std::uint16_t readDex = 343, giveDex = 344;
	Builder f(1);
	f.entry(0);
	f.op(readDex).u16(0x8004).op(giveDex).op(readDex).u16(0x8005).op(cmd::end);
	const Blob file = f.done();
	script::ScriptState s;
	PT_CHECK(script::start(s, one(file), {0, 0, 0}));
	PT_CHECK(script::step(s, commands, one(file), {}) && s.contexts.empty() && s.dexGiven);
	PT_CHECK(script::variable(s, 0x8004) == 0 && script::variable(s, 0x8005) == 1);
	PT_CHECK(script::load(script::save(s)) == s);
}

int main() {
	variablesAndFlags();
	saveAndLoad();
	flow();
	errors();
	waits();
	messages();
	movements();
	waitInCall();
	deterministic();
	soundWaits();
	bagTests();
	shopLists();
	playersRom();
	saveScript();
	section7Marks();
	doors();
	shoesAndVolume();
	dexGiven();
	return test::finish("script_test");
}
