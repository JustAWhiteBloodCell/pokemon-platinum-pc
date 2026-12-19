#pragma once

#include "frontier/engine.h"

// The Frontier commands the engine plays, by group (frontier-scripts.md); engine.cpp's Commands::engine adds them all.
namespace pt::frontier {

namespace command {
inline constexpr std::uint16_t kNothing = 0, kEnd = 1, kClose = 2, kSet = 6, kCopy = 7, kAdd = 8, kSubtract = 9,
							   kJump = 10, kJumpIf = 11, kCall = 12, kBack = 13, kCallIf = 14, kCompare = 32,
							   kCompareValues = 33, kSetEventVariable = 61, kGetEventVariable = 62,
							   kPlayerObject = 64;
inline constexpr std::uint16_t kChangeScene = 4, kFade = 19, kWaitFade = 20, kLoadLooks = 34, kDropLook = 35,
							   kAddPeople = 36, kRemovePerson = 37, kLoadSets = 42, kDropSet = 43, kAddObjects = 44,
							   kRemoveObject = 45, kShowObject = 47, kAnimate = 49, kStopWaiting = 50, kRandom = 56,
							   kSound = 85, kMove = 40, kWaitMoves = 41, kWaitAnimation = 51;
}  // namespace command

void addFlow(Commands &c);
// The scene's people, looks, objects, fades, sounds and random draws (commands_scene.cpp).
void addScene(Commands &c);
void addTower(Commands &c);
void addFactory(Commands &c);

// The Battle Tower's 132 0x28: the foe team of battle W + 0xC's trainer into w.foes, drawn from the Tower's sets with
// its generator (frontier-scripts.md, The Battle Tower's 132). Modes 0 and 1 only.
Result<void> buildTowerFoeTeam(script::TowerWork &w, const script::Input::FacilitySets &data);

}  // namespace pt::frontier
