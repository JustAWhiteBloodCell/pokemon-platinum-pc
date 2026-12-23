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
// The Battle Castle (commands_castle.cpp).
void addCastle(Commands &c);
// The Battle Arcade (commands_arcade.cpp).
void addArcade(Commands &c);
// The message box, menus, the YES/NO box and word slots (commands_text.cpp).
void addText(Commands &c);
// Waits, effects, records and sounds (commands_effects.cpp).
void addEffects(Commands &c);
void addSaves(Commands &c);
// Whether context `c`'s wait for one of addEffects' commands (Until::Count to Until::Music) is over.
Result<bool> effectsWaitOver(State &state, Context &c, script::ScriptState &field, const script::Input *input);
// One frame of 76's shake.
void stepShake(State &state);
// Whether the menu (Until::Menu) or YES/NO box (Until::YesNo) context `c` waits on is answered by this frame's
// keys: up and down move the cursor, A answers, B answers when it may. The answer goes to the box's variable.
Result<bool> answered(State &state, Context &c, const script::Input *input);

// Steps the Factory's open screen (Until::Screen) by this frame's new presses `keys`; true once it is closed, its
// answers in FactoryWork::picks (frontier-factory.md, The screens).
Result<bool> stepFactoryScreen(State &state, std::uint16_t keys);

// The Battle Tower's 132 0x28: the foe team of battle W + 0xC's trainer into w.foes, drawn from the Tower's sets with
// its generator (frontier-scripts.md, The Battle Tower's 132). Modes 0 and 1 only.
Result<void> buildTowerFoeTeam(script::TowerWork &w, const script::Input::FacilitySets &data);

}  // namespace pt::frontier
