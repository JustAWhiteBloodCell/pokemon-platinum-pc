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

inline constexpr std::uint16_t kDesignMember = 2;  // contest_data.narc's
// The special judge's place (work +0x11E): always the middle judge, where 250 puts the judge it draws (C11).
inline constexpr std::uint8_t kSpecialJudgePlace = 1;
inline constexpr std::size_t kDesignBytes = 0x54;

// The theme (the stage set, 0-11) from 250's first draw r: at Master r % 12, below it a list that grows with the rank.
[[nodiscard]] std::uint8_t themeOf(std::uint8_t rank, std::uint16_t r);

// One accessory a computer entrant's design places.
struct Accessory {
	std::uint8_t id = 0, x = 0, y = 0;
	std::int8_t layer = 0;
	bool operator==(const Accessory &) const = default;
};
// A computer entrant's dress-up design (contest_data member 2): its accessories, a Pokémon look and a backdrop.
struct Design {
	std::vector<Accessory> accessories;
	std::int8_t look = 0;
	std::uint8_t backdrop = 0;
	bool operator==(const Design &) const = default;
};
// Fails on a size that is not whole designs, or a design with more than kWornAtMost accessories or an id past the
// points' tables.
[[nodiscard]] rom::Result<std::vector<Design>> readDesigns(rom::Bytes member);
// The dress-up value of a design: its accessories' points for the theme.
[[nodiscard]] rom::Result<int> dressUpValue(const Design &design, const ThemePoints &theme);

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
	std::uint8_t specialJudge = kSpecialJudgePlace;
	std::uint8_t theme = 0;
	dance::Tables dance;
	std::vector<acting::Rule> rules;
	acting::BasePoints base{};
	std::vector<Design> designs;                         // the computers' dress-up designs
	std::array<ThemePoints, kThemes> themes{};
};

// The player's play: the presses of each Dance pass (8: two per lead's turn), and the move and judge of each Acting
// turn. A move the player may not show again is taken as the next of its moves it may.
struct PlayerPlay {
	std::array<std::vector<dance::Press>, 2 * kEntrants> dance;
	std::array<acting::Choice, acting::kTurns> acting{};
};

// The orders the rounds start from: the Dance's leads (fixed), Acting's first turn (250's; after a Dance, the Visual
// and Dance scores' sum, highest first, an earlier entrant first on a tie).
struct StageOrders {
	std::array<std::uint8_t, kEntrants> danceLeads{3, 2, 1, 0};
	std::array<std::uint8_t, kEntrants> actingFirst{0, 1, 2, 3};
};
[[nodiscard]] std::array<std::uint8_t, kEntrants> afterDance(const std::array<std::int16_t, kEntrants> &visual,
															 const std::array<std::int16_t, kEntrants> &dance);

struct StageResult {
	Scores scores{};
	std::array<int, kEntrants> totals{};
	std::array<std::uint8_t, kEntrants> places{};
	bool operator==(const StageResult &) const = default;
};

enum class StagePhase : std::uint8_t { Dance, Acting, Done };

// The stage played a step at a time, as its screens show it: Visual as it starts, then each Dance pass and each Acting
// turn with the player's play, then the results. playStage gives the same as these steps.
class Stage {
public:
	// Fails on a mode play refuses (the link modes, 4, 6 and 8). In practice the one round is played and only the
	// player's place is given; Acting starts with the player last.
	[[nodiscard]] static rom::Result<Stage> start(StageRules rules, const std::array<StageEntrant, kEntrants> &entrants,
												  const StageOrders &orders, std::uint32_t fieldWord);

	[[nodiscard]] StagePhase phase() const { return phase_; }
	[[nodiscard]] const StageRules &rules() const { return rules_; }
	[[nodiscard]] const std::array<StageEntrant, kEntrants> &entrants() const { return entrants_; }
	[[nodiscard]] const Scores &scores() const { return result_.scores; }

	// The Dance: its tempo, the pass to play (0-7, two for each lead's turn) and its lead.
	[[nodiscard]] const dance::Tempo &tempo() const { return tempo_; }
	[[nodiscard]] std::uint8_t dancePass() const { return pass_; }
	[[nodiscard]] std::uint8_t lead() const;
	// Plays the pass with the player's presses; its judged steps. Fails outside the Dance.
	[[nodiscard]] rom::Result<std::vector<dance::Step>> playDancePass(std::span<const dance::Press> presses);

	// Acting: the round so far, and whether the player may show a move this turn.
	[[nodiscard]] const acting::Round &acting() const { return round_; }
	[[nodiscard]] bool mayShow(std::uint16_t move) const;
	// Plays a turn with the player's choice (a move it may not show is taken as the next of its moves it may); each
	// entrant's choice and what the turn gave. Fails outside Acting.
	struct ActingTurn {
		std::array<acting::Choice, kEntrants> choices{};
		acting::Turn turn;
	};
	[[nodiscard]] rom::Result<ActingTurn> playActingTurn(acting::Choice player);

	// The results, once the phase is Done.
	[[nodiscard]] const StageResult &result() const { return result_; }
	// The field generator's word: 250's as the stage started, moved by the stage's draws.
	[[nodiscard]] std::uint32_t field() const { return draws_.field(); }

private:
	Stage(StageRules rules, const std::array<StageEntrant, kEntrants> &entrants, const StageOrders &orders,
		  std::uint32_t fieldWord);
	void next();

	StageRules rules_;
	std::array<StageEntrant, kEntrants> entrants_{};
	StageOrders orders_;
	Draws draws_;
	dance::Tempo tempo_{};
	std::array<dance::Dancer, kEntrants> dancers_{};
	std::array<dance::DancerLcg, kEntrants> lcgs_{};
	std::uint8_t pass_ = 0;
	acting::Round round_;
	StagePhase phase_ = StagePhase::Done;
	StageResult result_;
};

// Plays the mode's rounds (Visual, Dance, Acting) and the results, drawing from `draws` in the game's order of the
// draws that decide something (O229). Fails on a mode play refuses and on what a round refuses.
[[nodiscard]] rom::Result<StageResult> playStage(const StageRules &rules, const std::array<StageEntrant, kEntrants> &entrants,
												 const PlayerPlay &player, const StageOrders &orders, Draws &draws);

}  // namespace pt::sim::contest
