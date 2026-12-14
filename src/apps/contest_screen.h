#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "input/controls.h"
#include "rom/rom.h"
#include "sim/contest_stage.h"

// Command 257's stage as the player plays it (docs/design/contest.md, The screens): Visual's scores, each Dance pass
// with the player's steps, each Acting turn's move and judge, then the results. The stage is played a step at a time
// (sim::contest::Stage); what the player did is handed back as a PlayerPlay, from which play plays the same stage.
namespace pt::apps {

enum class ContestPart : std::uint8_t {
	Visual,     // Visual's scores, until Confirm
	DanceReady, // a Dance pass about to start, until Confirm
	Dance,      // a pass running: its frames counted, the player's directions taken as steps
	DanceSeen,  // the pass's judged steps, until Confirm
	ActingMove, // choosing a move
	ActingJudge,// choosing a judge
	ActingSeen, // the turn's appeals, until Confirm
	Results,    // the totals and places, until Confirm
	Over,
};

// How the stage was played, for play to play it again.
struct ContestPlayed {
	sim::contest::PlayerPlay play;
};

class ContestScreen {
public:
	explicit ContestScreen(sim::contest::Stage stage);

	// One frame with the presses: in a Dance pass, a direction is a step (up, down, left, right as 1-4); choosing,
	// Up and Down move between the moves and Left and Right between the judges, Confirm picks and Cancel goes back
	// from the judge to the move; elsewhere Confirm goes on. Fails on what the stage refuses.
	[[nodiscard]] rom::Result<void> step(const input::Actions &pressed);

	[[nodiscard]] ContestPart part() const { return part_; }
	[[nodiscard]] const sim::contest::Stage &stage() const { return stage_; }
	// In a Dance pass, the frames from its start; the player's steps so far.
	[[nodiscard]] std::uint16_t passFrame() const { return passFrame_; }
	[[nodiscard]] const std::vector<sim::contest::dance::Press> &presses() const { return presses_; }
	// In a pass a computer leads, the computers' steps as the pass will have them (they answer the lead, not the
	// player), to show as their frames come; none when the player leads.
	[[nodiscard]] const std::vector<sim::contest::dance::Step> &computerSteps() const { return computerSteps_; }
	// The last pass's judged steps, and the last Acting turn.
	[[nodiscard]] const std::vector<sim::contest::dance::Step> &steps() const { return steps_; }
	[[nodiscard]] const std::optional<sim::contest::Stage::ActingTurn> &turn() const { return turn_; }
	// Choosing: the move slot (0-3) and judge (0-2) under the cursor.
	[[nodiscard]] std::uint8_t moveSlot() const { return moveSlot_; }
	[[nodiscard]] std::uint8_t judge() const { return judge_; }
	// Once over: what the player did.
	[[nodiscard]] std::optional<ContestPlayed> played() const;

private:
	void stepDance(const input::Actions &pressed);
	void stepMove(const input::Actions &pressed);
	void stepJudge(const input::Actions &pressed);
	[[nodiscard]] rom::Result<void> endPass();
	[[nodiscard]] rom::Result<void> playTurn();
	void afterRound();
	[[nodiscard]] rom::Result<void> startPass();

	sim::contest::Stage stage_;
	sim::contest::PlayerPlay play_;
	ContestPart part_ = ContestPart::Visual;
	std::uint16_t passFrame_ = 0;
	std::vector<sim::contest::dance::Press> presses_;
	std::vector<sim::contest::dance::Step> steps_, computerSteps_;
	std::optional<sim::contest::Stage::ActingTurn> turn_;
	std::uint8_t moveSlot_ = 0, judge_ = 0;
};

}  // namespace pt::apps
