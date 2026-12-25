#pragma once

#include <cstdint>
#include <functional>
#include <optional>

#include "sim/battle/state.h"

// What a trainer says during a single battle (docs/design/battle-view.md, Trainers' lines). It draws nothing and
// changes nothing of the battle, so the screen keeps it, not the simulation's state.
namespace pt::apps {

// The bank of the trainers' lines, and the kinds a battle shows (formats::trainerLine).
inline constexpr std::uint16_t kTrainerLines = 0x269;
// BeatenFirst, then BeatenSecond, stand for Beaten where one trainer led a double battle.
enum class TrainerSays : std::uint16_t { Beaten = 1, BeatenFirst = 4, BeatenSecond = 8, HitOnce = 13, Half = 14, Last = 15, LastHalf = 16 };

// The entry of a kind of line in kTrainerLines for the battle's trainer, none when the trainer has none.
using TrainerEntry = std::function<std::optional<std::uint16_t>(TrainerSays)>;

class TrainerLines {
public:
	// The turn played: its hits count, unless it brought in the foe's next Pokémon, for which the count and what was
	// said start again.
	void played(const sim::battle::Turn &turn, bool foeCameIn);
	// The line due now, before the menu for the next turn: the first kind that holds, was not said and has an entry.
	[[nodiscard]] std::optional<std::uint16_t> due(const sim::battle::BattleState &state, const TrainerEntry &entry);

	// What decides the next line.
	struct Said {
		std::uint32_t hits = 0;  // by either side, since the foe's Pokémon came in
		bool hit = false;        // once a battle
		bool half = false;       // these once for each of the foe's Pokémon
		bool last = false, lastHalf = false;
		bool operator==(const Said &) const = default;
	};
	[[nodiscard]] const Said &said() const { return said_; }
	void resume(const Said &said) { said_ = said; }

private:
	Said said_;
};

}  // namespace pt::apps
