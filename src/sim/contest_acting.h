#pragma once

// The contest's Acting round (docs/design/contest.md, Acting): four turns in which each entrant shows a move to a
// judge. A move's appeal is its contest effect's base points and what the effect adds; the judge's voltage moves by
// the move's kind; the next turn's order follows this turn's appeals.

#include <array>
#include <cstdint>

#include "rom/bytes.h"
#include "rom/rom.h"
#include "sim/contest.h"

namespace pt::sim::contest::acting {

inline constexpr std::uint8_t kJudges = 3, kTurns = 4, kEffects = 24;
inline constexpr std::int8_t kVoltageStep = 10, kVoltageFull = 50;

// The contest effects' table (ARM9, 24 records of 26 bytes): the base points (0, 10, 20 or 30) of each.
inline constexpr rom::CodeTable kEffectTable{std::nullopt, 0xF568C};
inline constexpr std::size_t kEffectRecord = 26;
using BasePoints = std::array<std::int8_t, kEffects>;
[[nodiscard]] rom::Result<BasePoints> readBasePoints(rom::Bytes table);

// What an entrant shows in a turn: the move, its contest effect and kind (move data bytes 0x0C and 0x0D), the judge.
struct Choice {
	std::uint16_t move = 0;
	std::uint8_t effect = 0, kind = 0, judge = 0;
	bool operator==(const Choice &) const = default;
};

// How an entrant's place in the next turn is set: by its appeal, first, last, or a slot effect 14 drew.
enum class NextOrder : std::uint8_t { ByAppeal, First, Last, Drawn };

// The round between turns.
struct Round {
	std::uint8_t category = 0;  // the contest's, which decides each kind's voltage change
	std::uint8_t specialJudge = 0;  // the judge 250 drew, whose full voltage gives more
	std::uint8_t turn = 0;  // turns played, 0-4
	std::array<std::uint8_t, kEntrants> order{0, 1, 2, 3};  // the entrant in each position
	std::array<std::int8_t, kJudges> voltage{};
	std::array<int, kEntrants> total{};
	std::array<std::uint16_t, kEntrants> lastMove{};  // which may not be shown again next turn
	std::array<std::uint16_t, kEntrants> repeatable{};  // a move effect 7 lets be shown again next turn
	std::array<bool, kEntrants> doubled{};  // effect 11: this turn's appeal doubles
	bool operator==(const Round &) const = default;
};

// What one turn gave each entrant.
struct Turn {
	std::array<int, kEntrants> appeal{};
	std::array<int, kEntrants> voltageBonus{};  // 50, or 80 at the special judge, for filling a judge's voltage
	bool operator==(const Turn &) const = default;
};

// Whether an entrant may show a move this turn: not last turn's, unless effect 7 kept it.
[[nodiscard]] bool mayShow(const Round &round, std::uint8_t entrant, std::uint16_t move);

// Plays a turn with each entrant's choice, in the round's order, and sets the next turn's order; effect 14 draws from
// `draws`. Fails on a move shown again, a judge past kJudges, an effect past kEffects, and the effects not yet read
// (6, 9 and 23); the round is then unchanged.
[[nodiscard]] rom::Result<Turn> playTurn(Round &round, const std::array<Choice, kEntrants> &choices,
										 const BasePoints &base, Draws &draws);

}  // namespace pt::sim::contest::acting
