#pragma once

// The contest's whole stage (docs/design/contest.md): the rounds the mode has, in order, then the results. Entrant 0
// is the player; 1-3 are the computers, in the work's record order.

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "rom/rom.h"
#include "sim/contest.h"
#include "sim/contest_acting.h"
#include "sim/contest_choice.h"
#include "sim/contest_dance.h"

namespace pt::sim::contest {

// What the stage knows of an entrant.
struct StageEntrant {
	Condition condition;
	int dressUp = 0;  // the dress-up value the dressing (the player's) or 250 (a computer's) gives
	std::array<acting::Known, 4> moves{};
	std::uint8_t skill = 0;  // a computer's, 0-3
	bool computer = true;
};

// The contest and the ROM's tables the rounds read.
struct StageRules {
	std::uint8_t rank = 0, category = 0, mode = 0;
	std::uint8_t specialJudge = 0;
	dance::Tables dance;
	std::vector<acting::Rule> rules;
	acting::BasePoints base{};
};

// The player's play: the presses of each Dance pass (8: two per lead's turn), and the move and judge of each Acting
// turn. A move the player may not show again is taken as the next of its moves it may.
struct PlayerPlay {
	std::array<std::vector<dance::Press>, 2 * kEntrants> dance;
	std::array<acting::Choice, acting::kTurns> acting{};
};

// The orders the rounds start from: the Dance's leads, Acting's first turn.
struct StageOrders {
	std::array<std::uint8_t, kEntrants> danceLeads{3, 2, 1, 0};
	std::array<std::uint8_t, kEntrants> actingFirst{0, 1, 2, 3};
};

struct StageResult {
	Scores scores{};
	std::array<int, kEntrants> totals{};
	std::array<std::uint8_t, kEntrants> places{};
	bool operator==(const StageResult &) const = default;
};

// Plays the mode's rounds (Visual, Dance, Acting) and the results, drawing from `draws` in the game's order of the
// draws that decide something (O229). Fails on a mode play refuses and on what a round refuses.
[[nodiscard]] rom::Result<StageResult> playStage(const StageRules &rules, const std::array<StageEntrant, kEntrants> &entrants,
												 const PlayerPlay &player, const StageOrders &orders, Draws &draws);

}  // namespace pt::sim::contest
