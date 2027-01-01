#pragma once

// The play tests' shared helpers and cases, split over play*_test.cpp (one executable): play_test.cpp's main and
// playersRom run them, each through a Part.

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <fstream>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "apps/play.h"
#include "formats/save.h"
#include "rom/rom.h"

namespace pt::play_test {

inline constexpr int kPrintedFrames = 400;  // a message is out by then at any text speed

inline sim::FieldState at(sim::Facing facing, sim::Motion motion, std::uint8_t cycle) {
	sim::FieldState s;
	s.facing = facing;
	s.motion = motion;
	s.cycle = cycle;
	return s;
}

// Written to PT_PLACE_SAVES/name.sav, where that folder is given, for the harness scripts that load them in the game.
inline void keepFile(const char *name, const std::vector<std::uint8_t> &file) {
	if (const char *folder = std::getenv("PT_PLACE_SAVES")) {
		std::ofstream(std::format("{}/{}.sav", folder, name), std::ios::binary)
			.write(reinterpret_cast<const char *>(file.data()), static_cast<std::streamsize>(file.size()));
	}
}

// A chip whose upper half holds both blocks, zero but for their footers (saves.md, Halves and blocks).
inline std::vector<std::uint8_t> blankChip() {
	std::vector<std::uint8_t> chip(formats::saveChipSize, 0xFF);
	std::fill(chip.begin() + formats::saveHalfSize, chip.end(), 0);
	for (std::size_t id = 0; id < 2; ++id) {
		const std::size_t base = formats::saveHalfSize + formats::saveBlockOffset[id];
		const std::size_t at = base + formats::saveBlockSize[id] - formats::saveFooterSize;
		const auto put = [&](std::size_t to, std::uint32_t v, std::size_t n) {
			for (std::size_t i = 0; i < n; ++i)
				chip[to + i] = static_cast<std::uint8_t>(v >> 8 * i);
		};
		put(at, 1, 4);
		put(at + 4, 1, 4);
		put(at + 8, static_cast<std::uint32_t>(formats::saveBlockSize[id]), 4);
		put(at + 12, formats::saveFooterMagic, 4);
		put(at + 16, static_cast<std::uint32_t>(id), 2);
		put(at + 18, formats::saveCrc16(std::span(chip).subspan(base, formats::saveBlockSize[id] - formats::saveFooterSize)), 2);
	}
	return chip;
}

// The share of the cases that one run takes: every `count`th, from `index`. Every case goes through run(), so that the
// parts together run each case once.
struct Part {
	std::size_t index = 0, count = 1;
	std::size_t seen = 0, taken = 0;

	// "K/N", K below N.
	bool parse(std::string_view text) {
		const auto slash = text.find('/');
		if (slash == std::string_view::npos) {
			return false;
		}
		const auto number = [](std::string_view digits, std::size_t &into) {
			const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), into);
			return error == std::errc{} && end == digits.data() + digits.size();
		};
		return number(text.substr(0, slash), index) && number(text.substr(slash + 1), count) && index < count;
	}

	template <typename Case, typename... Args>
	void run(Case test, Args &&...args) {
		if (seen++ % count == index) {
			++taken;
			test(std::forward<Args>(args)...);
		}
	}
};

// The cases, each described where it is defined.
void warpsBack(const rom::Image &image, const apps::PlayOptions &base);
void warpPassages(const rom::Image &image, const apps::PlayOptions &base);
void walksOutOfDoor(const rom::Image &image, const apps::PlayOptions &base);
void stairsCountNoStep(const rom::Image &image, const apps::PlayOptions &base);
void liftsRide(const rom::Image &image, const apps::PlayOptions &base);
void fishing(const rom::Image &image, const apps::PlayOptions &base);
void triggerRunAndBike(const rom::Image &image, const apps::PlayOptions &base);
void warpUnderTrigger(const rom::Image &image, const apps::PlayOptions &base);
void distortionTrigger(const rom::Image &image, const apps::PlayOptions &base);
void distortionLift(const rom::Image &image, const apps::PlayOptions &base);
void distortionArrival(const rom::Image &image, const apps::PlayOptions &base);
void distortionFirstPicture(const rom::Image &image, const apps::PlayOptions &base);
void distortionHop(const rom::Image &image, const apps::PlayOptions &base);
void distortionExit(const rom::Image &image, const apps::PlayOptions &base);
void distortionWalkIn(const rom::Image &image, const apps::PlayOptions &base);
void distortionLoss(const rom::Image &image, const apps::PlayOptions &base);
void darkRooms(const rom::Image &image, const apps::PlayOptions &base);
void legendPlayed(const rom::Image &image, apps::PlayOptions options);
void frontierSceneChange();
void frontierSceneText();
void frontierBattle();
void frontierFactoryRom(const rom::Image &image, const fs::Tree &tree);
void bagPush(const rom::Image &image, const apps::PlayOptions &base);
void bagWay(const rom::Image &image, const apps::PlayOptions &base);
void bagsStay(const rom::Image &image, const apps::PlayOptions &base);
void canalaveLift(const rom::Image &image, const apps::PlayOptions &base);
void savedPlaces(const rom::Image &image, const apps::PlayOptions &base);
void liftRidesInPlay(const rom::Image &image, const apps::PlayOptions &base);
void soundsStopped(const rom::Image &image, const apps::PlayOptions &base);
void messageAtOnce(const rom::Image &image, const apps::PlayOptions &base);
void goodsShopSold(const rom::Image &image, const apps::PlayOptions &base);
void storeListsFilled(const rom::Image &image, const apps::PlayOptions &base);
void droppedAfterWarp(const rom::Image &image, const apps::PlayOptions &base);
void failedStepKept(const rom::Image &image, const apps::PlayOptions &base);
void droppedSighting(const rom::Image &image, const apps::PlayOptions &base);
void leftBattle(const rom::Image &image, const apps::PlayOptions &base);
void leftGiratina(const rom::Image &image, const apps::PlayOptions &options);
void playedGiratina(const rom::Image &image, const apps::PlayOptions &options);
void refusedChoices(const rom::Image &image, const apps::PlayOptions &options);
void triedUntold(const rom::Image &image);
void noticeOnce(const fs::Tree &tree);
void noticeDrawn(const rom::Image &image, const fs::Tree &tree, apps::PlayOptions options);
void trainerSees(const rom::Image &image, const apps::PlayOptions &base);
void twoTrainersTogether(const rom::Image &image, const apps::PlayOptions &base);
void spearPillarGrunts(const rom::Image &image, const apps::PlayOptions &base);
void cutAndSmash(const rom::Image &image, const apps::PlayOptions &base);
void companionPair(const rom::Image &image, const apps::PlayOptions &base);
// The Poké Radar on Route 201 (play_radar_test.cpp).
void pokeRadar(const rom::Image &image, const apps::PlayOptions &base);
// The grass before people's legs (play_grass_test.cpp).
void grassUnderfoot();
void grassInPlay(const rom::Image &image, const apps::PlayOptions &base);
// The shadow under people (play_shadow_test.cpp).
void shadowLooks();
void shadowInPlay(const rom::Image &image, const apps::PlayOptions &base);
// The Hearthome Gym's dark rooms (play_dark_test.cpp).
void beamsAndFog();
void darkRoomInPlay(const rom::Image &image, const apps::PlayOptions &base);
// The picture shakes after a step on which poison hurts, and the sound is heard once.
void poisonShakes(const rom::Image &image, const apps::PlayOptions &base);
void servedAtOnce();
void mailboxUsed(const rom::Image &image, const apps::PlayOptions &base);
void hallLookedAt(const rom::Image &image, const apps::PlayOptions &base);
void capsulesEdited(const rom::Image &image, const apps::PlayOptions &base);
void lettersWritten(const rom::Image &image, const apps::PlayOptions &base);
void interviewAnswered(const rom::Image &image, const apps::PlayOptions &base);
void tramRidden(const rom::Image &image, apps::PlayOptions options);
void sailed(const rom::Image &image, apps::PlayOptions options);
void ownColors(const rom::Image &image, const apps::PlayOptions &options);
void towerRest();
void frontierGiven();
void usedRecordsGiven();
void fameEntriesGiven();
void boxMembersGiven();
void fixedPhraseFound();
void swirlServed();
void eventSlots();
void friendshipGains();
void gardenKept();
void canCourse();
void rowWatered(const rom::Image &image, const apps::PlayOptions &base);
void gardenStarts(const rom::Image &image, const apps::PlayOptions &base);
void plantsDrawn(const rom::Image &image, const apps::PlayOptions &base);
void printsLeft();
void tracesLeft();
void atTheCenter(const rom::Image &image, const apps::PlayOptions &base);
void lintelHides(const rom::Image &image, const apps::PlayOptions &base);
void watersInPlay(const rom::Image &image, const apps::PlayOptions &base);
void tracesInPlay(const rom::Image &image, const apps::PlayOptions &base);
void printsInPlay(const rom::Image &image, const apps::PlayOptions &base);
void boulderSettles();
void modelsMove(const rom::Image &image, const apps::PlayOptions &base);
void patchPlanted(const rom::Image &image, const apps::PlayOptions &base);
void honeyTree(const rom::Image &image, const apps::PlayOptions &base);
void clockTicks(const rom::Image &image, const apps::PlayOptions &base);
void starsCounted();
void paddedNumbers();
void battleWords();
void walkwayPlaced();
void marshStepped();
void boxSlotsCounted();
void conditionsGiven();
void propAnimated(const rom::Image &image, const fs::Tree &tree, apps::PlayOptions options);
void liftDrawn(const rom::Image &image, const fs::Tree &tree, apps::PlayOptions options);
void fromSave(const rom::Image &image, const apps::PlayOptions &base);
void continuesAtReturn(const rom::Image &image, const apps::PlayOptions &base);
void ridesFromSave(const rom::Image &image, const apps::PlayOptions &base);
void savesFromPlay(const rom::Image &image, const apps::PlayOptions &base);
void playersSaveCatch(const rom::Image &image, const apps::PlayOptions &base);
void messageBox();
void talking(const rom::Image &image, apps::PlayOptions options);
void itemBall(const rom::Image &image, apps::PlayOptions options);
void sweetScent(const rom::Image &image);
void marshBattle(const rom::Image &image, std::uint16_t balls);
void eggHatched(const rom::Image &image);
void grassToBattle(const rom::Image &image);
void surfToBattle(const rom::Image &image);
void surfAcross(const rom::Image &image);
void doublesThrough(const rom::Image &image);
void gamesWalks(const rom::Image &image);
void fieldMoveStart(const rom::Image &image, apps::PlayOptions options);
void registeredItem(const rom::Image &image, apps::PlayOptions options);
void menuAfterScript(const rom::Image &image, apps::PlayOptions options);
void strengthPush(const rom::Image &image, apps::PlayOptions options);
void mart(const rom::Image &image, apps::PlayOptions options);
void starterPick(const rom::Image &image, apps::PlayOptions options);
void tradeFromPlay(const rom::Image &image, apps::PlayOptions options);
void oreburghTrade(const rom::Image &image, apps::PlayOptions options);
void namesMember(const rom::Image &image, const apps::PlayOptions &base);
void namesStoneWord(const rom::Image &image, const apps::PlayOptions &base);
void phraseServed(const rom::Image &image, const apps::PlayOptions &base);
void autographServed(const rom::Image &image, const apps::PlayOptions &base);
void moveLearnClosed(const rom::Image &image, const apps::PlayOptions &base);
void boxesServed(const rom::Image &image, const apps::PlayOptions &base);
void pcThroughBoxes(const rom::Image &image, const apps::PlayOptions &base);
void canalaveShip(const rom::Image &image, const apps::PlayOptions &base);
void wifiDesk(const rom::Image &image, const apps::PlayOptions &base);
void dayCareServed(const rom::Image &image, const apps::PlayOptions &base);
void dayCareLastSlot(const rom::Image &image, const apps::PlayOptions &base);
void orbReturned(const rom::Image &image, const apps::PlayOptions &base);
void oreburghTradeSaved(const rom::Image &image, const apps::PlayOptions &base);
void friendshipChecker(const rom::Image &image, apps::PlayOptions options);
void contestStage(const rom::Image &image, apps::PlayOptions options);
void windworksDrifloon(const rom::Image &image, apps::PlayOptions options);
void giratinaFormed(const rom::Image &image, apps::PlayOptions options);
void deoxysFormed(const rom::Image &image, apps::PlayOptions options);
void rematchTable(const rom::Image &image);
void giratinaOriginBattle(const rom::Image &image, apps::PlayOptions options);
void entryMoves(const rom::Image &image, const apps::PlayOptions &base);
void borderWalked(const rom::Image &image, const apps::PlayOptions &base);
void levelScripts(const rom::Image &image, apps::PlayOptions options);
void opening(const rom::Image &image, apps::PlayOptions options);
void saveScript(const rom::Image &image, apps::PlayOptions options);
void saveThrough(const rom::Image &image, const apps::PlayOptions &base);
void textSpeed(const rom::Image &image, const apps::PlayOptions &options);

}  // namespace pt::play_test
