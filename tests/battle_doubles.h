#pragma once

// The double battle tests' shared helpers and cases, split over battle_doubles*_test.cpp (one executable).

#include <cstdint>
#include <optional>

#include "sim/battle.h"

using namespace pt;
using namespace pt::sim::battle;
using formats::move::Move;

// Each is described where it is defined.
std::string fields(const Battler &got, const Battler &want);
Move mv(std::uint16_t effect, std::uint8_t kind, std::uint8_t power, std::uint16_t target,
        std::int8_t priority = 0);
Data data();
Battler fighter(std::uint16_t speed, std::uint16_t move = 33);
BattleState four(std::uint16_t s0, std::uint16_t s1, std::uint16_t s2, std::uint16_t s3, std::uint32_t seed);
int drawsBetween(sim::Lcg before, const sim::Lcg &after, int limit = 200);
void gravityAi();
void ai();
void flagsPerFoe();
void turns();
void statMoves();
void replacements();
void switchesByChoice();
void allOthers();
void surfDoubles();
void menuChecks();
void heldUntilReplaced();
void saveAndLoad();
void multis();
void trainersSwitch();
void sorting();
void passes();
void leaving();
void openings();
void followMe();
void lightningRod();
void rodShown();
void touchReturned();
void touchEachStrike();
void spentBySpite();
void struggling();
void ghostsUntouched();
void partnersHealBell();
void speciesGuess();
void digDoubles();
void uTurnDoubles();
void rampageDoubles();
void pressureDoubles();
void bideFells();
void beatUpDoubles();
void metronome();
void metronomeUnderGravity();
void aiFourTimesStatus();
void perishDoubles();
void teeterDance();
void brickBreakDoubles();
void keptOffRetargets();
void bondDoubles();
void assuranceDoubles();
void wildFieldChoice();
void aiInfatuated();
void aiTouchesNone();
void sideAndSelf();
void gravityAndMimic();
void revenge();
std::optional<Action> actionBy(const Result<Turn> &t, std::uint8_t who);
void suckerPunch();
void swagger();
void recharge();
void freezeChance();
void willOWisp();
void safeguard();
void tailwind();
void sandstorm();
void sunnyDay();
void roar();
void rainAndHail();
void chatter();
void uproar();
void stealthRock();
void flail();
void protect();
void taunt();
void curse();
void spite();
void gustAndSplash();
void charge();
void magnitude();
void endeavor();
void rage();
void hiddenPower();
void encore();
void selfdestruct();
void rollout();
void endure();
void leechSeed();
void copycat();
void assist();
void mirrorMove();
void stockpile();
void payback();
void itemless();
void tickle();
void disable();
void worrySeed();
void helpingHand();
void survey2();
void friendship();
void toxic();
void heldItems();
void earthquake();
void gamesTurns();
void gamesOpenings();
void trainersSurvey();
