#pragma once

// The battle screen tests' helpers and cases, split over battle_screen*_test.cpp (one executable).

#include <cstdint>
#include <initializer_list>

#include "apps/battle_screen.h"
#include "sim/options.h"

namespace pt::battle_screen_test {

using apps::Beat;

using input::Action;

inline input::Actions press(std::initializer_list<Action> actions) {
	input::Actions out;
	for (const Action a : actions) {
		out.set(static_cast<std::size_t>(a));
	}
	return out;
}

inline apps::BattleText text() {
	apps::BattleText t;
	t.battle.resize(1300);
	t.moveUse.resize(1500);
	t.species.resize(494);
	return t;
}

inline sim::battle::Data data() {
	sim::battle::Data d;
	d.moves.resize(500);
	d.moves[33] = {.kind = 0, .power = 35, .type = 0, .accuracy = 95, .pp = 35};
	d.moves[45] = {.kind = 2, .power = 0, .type = 0, .accuracy = 100, .pp = 40};
	d.moves[75] = {.kind = 0, .power = 55, .type = 12, .accuracy = 95, .pp = 25};
	d.types.rows = {{12, 11, 20}, {12, 12, 5}};  // grass against water, against grass
	d.types.split = 2;
	d.species.resize(494);
	d.species[387].genderRatio = 31;
	d.species[396].genderRatio = 127;
	return d;
}

inline sim::battle::BattleState battle(sim::battle::Kind kind) {
	sim::battle::BattleState s;
	s.kind = kind;
	s.battlers[0] = {.species = 387, .types = {12, 12}, .level = 6, .hp = 23, .maxHp = 23, .moves = {33, 45, 0, 0}, .pp = {35, 0, 0, 0}};
	s.battlers[1] = {.species = 396, .types = {0, 2}, .level = 3, .hp = 15, .maxHp = 15, .moves = {33, 45, 0, 0}, .pp = {35, 40, 0, 0}};
	s.battlers[0].personality = 0x80;
	s.battlers[1].personality = 0x10;
	return s;
}

// Steps until the menu shows or the screen is done; returns the frames taken.
inline std::uint32_t runBeats(apps::BattleScreen &screen, const apps::Pacing &pacing) {
	std::uint32_t frames = 0;
	while (screen.menu == apps::BattleMenu::None && !screen.done && frames < 100000) {
		(void)apps::stepBattleScreen(screen, {}, pacing);
		++frames;
	}
	return frames;
}

// The cases, each described where it is defined.
void doubles();
void multi();
void rowsOfTwo();
void comersInADouble();
void bothInADouble();
void switchInADouble();
void trainersSwitchInADouble();
void openingInADouble();
void bagInADouble();
void openingOfAPair();
void passesInADouble();
void opening();
void moveSounds();
void menu();
void turn();
void berry();
void throwing();
void callers();
void switching();
void batonPassPicks();
void question();
void newcomers();
void turnsEnd();
void stages();
void halts();
void heldLines();
void statuses();
void begun();
void arrivals();
void aids();
void heldLetters();
void walkToBattle(apps::Game &g, const apps::BattlePlay &play);
void withoutPp(const rom::Image &image, const fs::Tree &tree, std::uint8_t growls);
void newcomerInPlay(const rom::Image &image, const fs::Tree &tree, const render::Device &device);
void drawnMoves(const rom::Image &image, const fs::Tree &tree, const render::Device &device);
// Where the menu asks for a command: whether each side is shown as the game's battle has it.
bool shownAsInGame(const apps::BattlePlay &play, const apps::Game &game);
void playersRom();
void playersGame();
void formsInPlay();
void openingParts();
void cryDelays();
void ballColors();
void thrownBall();
void openingInPlay();

}  // namespace pt::battle_screen_test
