#pragma once

// What the battle says of stat stages (docs/design/battle-view.md, Stat changes): shared by the single and the double
// battle's screens, and by nothing else.

#include "apps/battle_screen_parts.h"

#include <array>
#include <deque>
#include <functional>
#include <span>
#include <vector>

namespace pt::apps::battle_parts {

// Where the lines go, and how a battler is drawn and told of: its battler, and 0, 1 or 2 for the player's, a wild one or
// a trainer's.
struct StageTeller {
	std::deque<Beat> &beats;
	const BattleText &text;
	const Pacing &pacing;
	std::function<const Battler &(std::uint8_t)> who;
	std::function<std::uint16_t(std::uint8_t)> form;
	std::function<std::array<std::vector<std::uint16_t>, 2>(std::uint8_t)> trainer;  // foe b's: its class and name
	bool ofFour = false;  // a double battle
	[[nodiscard]] bool scene() const { return pacing.move != pacing.moveNoScene; }  // the battle scene is on
};

// A single battle's: who comes in in place of who is drawn. A double battle's: who is drawn.
[[nodiscard]] StageTeller tellerOf(BattleScreen &screen, const BattleText &text, const Pacing &pacing);
[[nodiscard]] StageTeller tellerOf(DoubleScreen &screen, const BattleText &text, const Pacing &pacing);

// Every page of `said`, whose other fields name its buffers.
void say(const StageTeller &teller, Beat said);

// Gives the line that the menu has just made, the only beat, its time: the menu's step does not have the text.
void timeMenuLine(const StageTeller &teller);

// The place among seven entries for a line of a battler of form `one` about a battler of form `other`.
[[nodiscard]] std::uint16_t pairForm(std::uint16_t one, std::uint16_t other);

// Whether the move whose targets are the first of `actions` first tells of a stage that stays, and only then plays its
// animation, if at all.
[[nodiscard]] bool tellsFirst(std::span<const sim::battle::Action> actions);

// The lines of an action's stages: one that stays, then those that moved, the first of a battler after the change's sound.
// `animate` plays the move's animation where it still `waits` for a stage that moves.
void tellStages(const StageTeller &teller, const sim::battle::Action &action, bool &waits, const std::function<void()> &animate);

// The foes of battler `b` in a double battle, the fastest first.
[[nodiscard]] std::vector<std::uint8_t> foesBySpeed(const BattleState &state, std::uint8_t b);

// The lines of battler `b`'s Intimidate as it comes in, if it has it: each of `foes` in turn.
void tellIntimidate(const StageTeller &teller, std::uint8_t b, std::span<const std::uint8_t> foes, const BattleState &state);

}  // namespace pt::apps::battle_parts
