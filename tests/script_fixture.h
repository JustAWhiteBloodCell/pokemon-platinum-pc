// The script tests' shared parts: the command ids they use, a script builder and runners (script_test.cpp,
// script_world_test.cpp).

#pragma once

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
						changePlayer = 203, applyPlayer = 204, giveItem = 123, takeItem = 124, bagRoom = 125, bagHas = 126, removePerson = 101, setMovement = 109, openStarters = 180, takeStarter = 181, restartField = 161, blankScreens = 337, bufferOtherName = 207, readStarter = 222, rivalBattle = 293, givePokemon = 150, bufferRivalStarter = 220, bufferThirdStarter = 834, readStepMark = 355, setStepMark = 356, clearStepMark = 357, pauseMovement = 98, resumeMovement = 99, playMusic = 80, partyMemberSpecies = 408, bufferNumber = 213, makeStandIn = 776, dropStandIn = 777, setUpList = 68, partyCount = 375, memberWithMove = 154, bufferMemberName = 214, cutIn = 197, startBreak = 670, surf = 192, waterfall = 193, rockClimb = 191, flash = 195, defog = 196, strengthFlag = 463, flashFlag = 464, defogFlag = 465, readCompanion = 352, setCompanion = 353, readFame = 358, setFame = 359, giveWatch = 305, hasWatch = 306, addWatchApp = 307, hasWatchApp = 308, addListOption = 70, showList = 71, regionalSeenCount = 286, markSection12 = 674, giveJournal = 460, addJournal = 461, addRecord = 566, interview = 567, showBankMessage = 507, phraseWord = 579, originBattle = 793, regionalComplete = 488, dailyNumber = 631, speciesSeen = 823, strollEntry = 737, bufferGoodsWithArticle = 830, nineOrMore = 736, memberLevel = 632,
						lastBattleEnd = 788, setPassValue = 453, dayCareEgg = 366, dayCareNames = 365, dayCareFighters = 412, dayCareTakeBack = 420, dayCareRefuse = 424, dayCareGiveEgg = 425, returnOrb = 798, openDayCarePick = 656, dayCarePick = 657, openSummary = 406, summaryShown = 407, partyHolds = 815, dayCarePrice = 426, dayCareLevels = 430, dayCareMemberSpecies = 431, dayCareLeave = 432, dayCareWords = 444, dayCareCompatibility = 446, memberNature = 530, hasRegis = 619,
						bufferGoodsName = 223, bufferItemPlural = 829,
						storeListAdd = 135, storePairAdd = 143, bufferTrapName = 224, bufferTreasureName = 225, villaOrder = 783, friendCount = 676, recordRoom = 568, playerFacing = 445, showPeople = 813, unshowPeople = 814, unshowLifted = 825, liftPerson = 824, placePerson = 391, moveTemplate = 390, countStars = 702, readFrontierByte = 484, rankTowerStreak = 480, clearFactoryStreak = 709, clearHallStreak = 721, clearCastleStreak = 725, clearArcadeStreak = 732, pickWarps = 645, timeOfDay = 438, addPerson = 100, warpPlayer = 190, warpBack = 516, setTemplateMovement = 392, nothing505 = 505, countFitBut = 411, stopMusic = 81, setTemplateFacing = 393, randomBelow = 439, randomBelowToo = 440, giveDexGenders = 556, giveDexLanguages = 555, clockPassed = 803, showMessageBy = 45, anyVirus = 281, clearCompanion = 354, moveWarp = 394, playOnPlayer7 = 87, fadeMusic = 84, unfadeMusic = 85, resetSpecialSlot = 754, recordUsed = 302, checkHeaps = 787, restartMusic = 82, menuFromRight = 826, menuFromBottom = 827, markSpot = 812, openShop = 328, openBadgeShop = 327, setUpMenu = 64, setUpOwnMenu = 65, addOption = 66, addValuesOption = 669, showMenu = 67, setFlagNamed = 34, isMachine = 127, itemPocket = 128, healParty = 334, hasBadge = 347, giveBadge = 348, addScore = 608, addScoreToo = 778, timedRun = 595, openBattlePointsShop = 728, setEventMark = 624, moveSign = 395, bufferAccessory = 609, bike = 200, weekday = 564, hour = 616, bufferLook = 217, bufferLooks = 340, lookClass = 341, setLook = 342, lookId = 668, bufferClass = 836, clearBuffer = 838, hatchedCount = 410, keepPerson = 108, loadTrade = 550, tradeWanted = 552, makeTrade = 553, endTrade = 554, openPartyPick = 677, partyPick = 403, firstNotEgg = 583, friendship = 441, wildBattle = 701, wildBattle292 = 292, storeRoom = 133, storeAdd = 131, section12Count = 586, resetGym = 713, turnGym = 714, bufferMemberSpecies = 208, bufferAppName = 215, bufferFloor = 839, bufferAccessoryWithArticle = 835, partyHasSpecies = 448, makeFocus = 102, dropFocus = 103, raisePeople = 817, unshowRaised = 818, giveEgg = 151, notPlayersMember = 409, countRecord = 485, recordMember = 696, nameMember = 187, openPlainPick = 401, caughtCount = 289, dexRating = 291, showPicture = 520, closePicture = 521, groups = 541, endLink = 336, openContestPick = 404, contestPick = 405, resetLift = 369, rideHearthomeLift = 370, villaPerformance = 760, villaMusicBack = 761, musicNow = 762, aOrBHeld = 764,
						 villaRecord = 781, showWideList = 807,
						 contestPhotos = 168, outfitSpin = 198, runContest = 257, poffinCaseRoom = 650, contestSync = 248, rasterOff = 275, rasterOn = 276,
						 wirelessIconOn = 688, wirelessIconOff = 689, nameStoneWord = 625, bufferStoneWord = 626, setMusicVolume = 819, shakePerson = 617, ownedRotomForms = 770,
						 contestMessage = 47, setUpContest = 250, closeContest = 251, contestSyncWait = 249, joinContest = 256,
						 entrantName = 253, entrantPokemonName = 254, contestNumber = 255, contestRankWord = 258,
						 contestCategoryWord = 259, playerEntrant = 265, entrantLook = 266, contestKind = 268,
						 contestSettings = 272, entrantPlace = 267, startFlashes = 273, waitFlashes = 274,
						 contestTextOn = 279, contestTextOff = 280, winnerName = 260, winnerPokemonName = 262, contestPlace = 263,
						 winnerEntrant = 264, playerLost = 277, hasContestRibbon = 269, contestRibbonWord = 270, contestPrize = 271, resetWater = 367, pressWaterSwitch = 368, setUpLift = 603, liftMovable = 605, rideLift = 604, clearMapBlock = 372, badgeCount = 349, seenCount = 288, onBicycle = 199, previousZone = 512, floorFrom = 284, openMoneyBox = 114, closeMoneyBox = 115, redrawMoneyBox = 116, openCoinBox = 117, closeCoinBox = 118, redrawCoinBox = 119, setRespawn = 332, photoUsed = 303, hasMoney = 113, takeMoney = 419, takeMoneyRaw = 112, gameClear = 176, hasRibbon = 560, giveRibbon = 561, effortTotal = 563, teachTrendyWord = 637, allTrendyWords = 639, bufferValueNumber = 640, prizeEntry = 678, takeCoins = 680, hasCoins = 681, tutorList = 742, openTutorCosts = 748, closeTutorCosts = 749, countChangedRotom = 771, lotteryNumber = 590, bestIdMatch = 591, bufferBoxMemberName = 593, wallpaperPhrase = 585, phraseWords = 580, fixedPhrase = 682, setGiftPhrase = 684, setRotomForm = 772, formOf = 773, showListFrom = 774, hasMoneyValue = 427, addToRecordValue = 820, eggWaiting = 447, freeBoxSlots = 594, visitMarsh = 514, marshCatches = 795, condition = 641, openGoodsShop = 329, openShop330 = 330, drawWeather = 717, propAnimation = 572, shake = 671, undergroundCountA = 659, undergroundCountB = 646, undergroundCountC = 647, undergroundCountD = 648, storeVisits = 638,
						zoneNumber = 513, healMachine = 571, playCry = 76, holdPeople = 96, releasePeople = 97, facePlayer = 104,
						bufferPlayerName = 205, bufferItem = 209, bufferItemWithArticle = 828, bufferMachineMove = 211, bufferPocket = 210, isPlate = 679, getGender = 333, getStartedIndex = 228,
						callScript = 20, endCalled = 21, getMovement = 685,
						bufferRivalName = 206, getDoubleTrainer = 233, move = 94, waitMoves = 95,
						trainerMusic = 234, canFightDouble = 238,
						trainerBattle = 229, firstTrainerBattle = 239, partnerBattle = 672, whiteOut = 235, whiteOutField = 331, curePoison = 503, tvSetOp = 565, linkStatus = 338, guideMessage = 415, guideClose = 416, unionPeople = 322, unionTalkStart = 314, unionLine = 312, unionTalkEnd = 315, eggCount = 413, levelAtMost = 502, travel = 515, giveAccessory = 466, giveBackdrop = 469, notLost = 236, notWonOrCaught = 237, notCaught = 700, extraSaveMade = 727, clearPersonBit = 433, setPersonBit = 434, setUpTram = 526, tramAt = 528, setUpWalkways = 373, turnWalkways = 374, giratinaForms = 808, waitKeyOrWay = 50, hasSpecies = 610, hasEventMember = 811, findEventMember = 796, wifiApp = 758, drawPicks = 756, giveSeals = 148, addRecord780 = 780, ribbonCount = 559, nothing335 = 335, vsSeeker = 522, alwaysTwelve = 582, soundScene93 = 93, distortionEffect = 801, distortionEffectEnd = 802, leagueProp = 602, markSeen = 794, turnAtOnce = 396, legend = 763, setMapKindTen = 752, setUpOwnMenuToo = 69, makeExtraSave = 726, hasBadEgg = 695, closeField = 504, addToRecord = 821, bufferPaddedNumber = 757, rideTram = 527, sail = 573, showRecords = 437, unownSeenCount = 644, showFrontierRecord = 712, showTowerRecord = 473, showOtherGlyphs = 621, hallSpeciesCount = 805, fameEntries = 655, transferFull = 596, setEscapePoint = 693, bufferBackdrop = 627, percentRoll = 658, playerPlace = 791, startRoamer = 540, stopSound = 74, plantBerry = 387, bagPick = 376, itemPicked = 377, pocketHolds = 378, patchStage = 381, patchBerry = 382, patchMulch = 383, patchMoisture = 384, patchReady = 385, layMulch = 386, pickBerries = 389, showMessageAtOnce = 43, atTarget = 651, clearFlag614 = 614, treePose = 388, ballCapsules = 169, townMapView = 170, openBoxes = 171, overlay121 = 800, cardPick = 738, mysteryGift = 574, setReturnPoint = 283, floorBox = 285, orbsBack = 797, showMenuInColumns = 72, showTalkerMessage = 524, setMapBlockBits = 371, screenEffect = 525, phraseScreen = 782, contestRecord = 278, unnamed634 = 634, geonet = 517, phraseInterview = 165, hatch = 428, fieldNibble = 735, autograph = 299, specialWildBattle = 792, startPropRounds = 606, parkPropRounds = 607, addListedPerson = 785, removeListedPerson = 786,
						showBoard = 54, buildBoard = 55, boardRequest = 56, menuAfter = 60, bufferPlaceName = 226, memberKnowsMove = 153, hiddenPowerType = 767, accessoryFind = 535, accessoryRoom = 467, backdropOwned = 470, poffinHouseCheck = 472, poffinFill = 649, giftWord = 304, savePeople = 690, bufferBerryName = 379, teachMove = 548, moveTaught = 549, clearVariable403E = 623, bufferPlayerStarter = 219, bufferTrainerName = 755, readVariable403A = 534, itemCount = 766, fossilCount = 497, nthFossil = 501, revivedSpecies = 500, readVariable403E = 532, poffinRoom = 775, footprint = 570, unionRoom = 339, wifiMenu = 179, birthday = 642, slotMachine = 615, poffinCooking = 471, nothing = 0, dressUp = 166, tvRecord = 167, wifiTerminal = 178, recordLead = 768, dexDiploma = 490, dexDiplomaToo = 491, randomAccessory = 620, pickGardenSpecies = 492, slatherHoney = 295, honeyTreeState = 296, honeyTreeBattle = 297, stillHoneyTree = 298, playerHold = 529, flowerShop = 599, sealsHeld = 147, memberForm = 149, seenRegional = 536, readVariable403B = 538, combeePair = 612, binoculars = 518, cartridgeKind = 622, canRelearn = 543, relearnMove = 545, relearnTaught = 547, findNature = 531, memberTypes = 584, pickMoveToForget = 454, movePickedToForget = 455, knownMoveCount = 456,
						 forgetMove = 457, moveAt = 458, bufferMemberMove = 459,
						 compareSize = 449, recordSize = 450, bufferMemberSize = 451, bufferRecordSize = 452,
						 canLearnFromTutor = 741, pickMoveToReplace = 743, movePickedToReplace = 744, teachTutorMove = 745,
						 affordTutorMove = 746, payTutorMove = 747, gardenSpecies = 493, colosseumRules = 569, linkLead = 242, linkJoin = 243, wifiProfile = 675, wifiFeature = 759, strollRecord = 636, blinkPerson = 618, variable4040AtTen = 629, bufferBank624 = 765, speciesCount = 715, dexAllCaught = 489, setFlag97C = 613, clearFlag97C = 614, linkPlayers = 519, linkStep = 699, memberOfSpecies = 733, clearVariable403A = 533, rematchTrainer = 155, showMessageUnhurried = 46, addFriendship = 442, bufferMoveName = 212, bufferSpeciesWith = 218, linkSync = 309, linkClear = 310, setDeoxysForm = 611, bufferRibbonName = 562, bufferPhraseWord = 581, todaysSwarm = 227, startSwarms = 539, bufferBank202 = 380, bufferBank12 = 691, bufferBank13 = 837, setVariable403B = 537, addCoins = 121, canAddCoins = 630, libraryFilm = 784, clearSlotWords = 799, waitFrame = 790, startApproach = 182, approachDone = 183, sightKindOf = 184, sightTrainer = 185, holdMusic = 703, slopeRide = 201, readWeather = 789, holdPerson = 694, waitBoard = 57, boardPage = 58, leaveSign = 59, yesNo = 62,
						settleTalker = 523,
						openWindow = 51, trainerLine = 230, trainerKinds = 231, otherTrainerKinds = 232,
						waitSound = 75, waitCry = 77, playJingle = 78, waitJingle = 79;
// A command with no meaning yet (3 operand bytes).
constexpr std::uint16_t unknown = 316;  // a command with no meaning yet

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
[[maybe_unused]] script::Result<void> runAll(script::ScriptState &s, const Blob &file, std::uint16_t entry = 0,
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

}  // namespace
