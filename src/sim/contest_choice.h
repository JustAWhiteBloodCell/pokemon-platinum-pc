#pragma once

// How a computer entrant picks its Acting move and judge (docs/design/contest.md, Acting): the rules table scores its
// moves and the judges, then draws break the ties.

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "rom/bytes.h"
#include "rom/rom.h"
#include "sim/contest_acting.h"

namespace pt::sim::contest::acting {

// The rules (overlay 17, 165 records of 12 bytes).
inline constexpr rom::CodeTable kRulesTable{17, 0x18AF0};
inline constexpr std::size_t kRules = 165, kRuleRecord = 12;
struct Rule {
	std::uint8_t position = 0;  // the computer's place in this turn's order, 1-4
	std::uint8_t condition = 0;  // 1-28
	std::uint8_t target = 0;  // kOwnKindMoves, kStrongMoves, or a contest effect
	std::int8_t judges = 0;  // what the points give the judges the condition names: 0 none, 1 those, 2 and 3 the others
	std::array<std::int16_t, 4> points{};  // the first, plus the one for the computer's skill 1-3
	bool operator==(const Rule &) const = default;
};
inline constexpr std::uint8_t kOwnKindMoves = 0xF0, kStrongMoves = 0xF1, kStrongBase = 20;
[[nodiscard]] rom::Result<std::vector<Rule>> readRules(rom::Bytes table);

// A computer's move as the choice reads it.
struct Known {
	std::uint16_t move = 0;  // 0 for an empty slot
	std::uint8_t effect = 0, kind = 0;
};

// What the choice needs besides the round.
struct Chooser {
	std::uint8_t entrant = 0, skill = 0, rank = 0;  // skill 0-3, the record's flags bits 14-15
	std::uint8_t playerJudge = 0;  // the judge the player chose this turn
};

// Each move's points from the rules: its total and what each judge gets (before the avoidance draw). Fails on a rule's
// condition past 28.
struct MoveScore {
	int total = 0;
	std::array<int, kJudges> judges{};
	bool operator==(const MoveScore &) const = default;
};
[[nodiscard]] rom::Result<std::array<MoveScore, 4>> scoreMoves(const Round &round, const Chooser &who,
															   const std::array<Known, 4> &moves,
															   std::span<const Rule> rules, const BasePoints &base);

// The computer's move and judge. Fails on a rule's condition past 28, or with no move it may show.
[[nodiscard]] rom::Result<Choice> computerChoice(const Round &round, const Chooser &who,
												 const std::array<Known, 4> &moves, std::span<const Rule> rules,
												 const BasePoints &base, Draws &draws);

}  // namespace pt::sim::contest::acting
