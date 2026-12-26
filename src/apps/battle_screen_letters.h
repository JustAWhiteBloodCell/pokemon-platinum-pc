#pragma once

// The letters of a battle's lines and what a held key does to them (docs/design/battle-view.md, Letters).

#include "apps/battle_screen_parts.h"

namespace pt::apps::battle_parts {

// What the message box shows: none of `message` leaves it empty.
struct SaidLine {
	const formats::Message *message = nullptr;
	std::uint16_t page = 0;
	MessageBuffers buffers{};
};
[[nodiscard]] SaidLine saidLine(const BattleScreen &screen, const BattleText &text);
[[nodiscard]] SaidLine saidLine(const DoubleScreen &screen, const BattleText &text);

// Prints a frame of the line's letters, once after each step of the screen. `held`: Confirm or Cancel held; `fresh`: pressed
// anew. When they are out before their time, so are the line and what is timed from its last letter.
void printLine(BattleScreen &screen, const BattleText &text, const Pacing &pacing, bool held, bool fresh);
void printLine(DoubleScreen &screen, const BattleText &text, const Pacing &pacing, bool held, bool fresh);

}  // namespace pt::apps::battle_parts
