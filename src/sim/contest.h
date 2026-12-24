#pragma once

// The contest's stage (docs/design/contest.md): the Visual round's scores, the results' totals and places, and the
// stage's draws from the field generator, in one sequence.

#include <array>
#include <cstdint>
#include <span>

#include "rom/bytes.h"
#include "rom/rom.h"
#include "sim/rng.h"

namespace pt::sim::contest {

inline constexpr std::size_t kEntrants = 4;
inline constexpr std::uint8_t kCategories = 5;  // cool, beauty, cute, smart, tough: the contest stats' order
inline constexpr std::uint8_t kLinkRank = 4;  // the rank the link modes score at, after the four ranks

// The rounds a contest can have, in the order they run.
enum class Round : std::uint8_t { Visual, Dance, Acting };
inline constexpr std::size_t kRounds = 3;

// Whether a mode (the contest's mode, 0-8) has a round: 0 Visual and Acting, 1 Visual and Dance, 2 all three; the
// practice modes one each (3 and 4 Visual, 5 and 6 Dance, 7 and 8 Acting).
[[nodiscard]] bool hasRound(std::uint8_t mode, Round round);
// The practice modes the hall's desk offers (3, 5 and 7): their one round has no results' draws; the player's place is
// how many of the three computers scored more in it, so a tie goes to the player (design/contest.md, Practice).
[[nodiscard]] constexpr bool isPractice(std::uint8_t mode) { return mode == 3 || mode == 5 || mode == 7; }

// What the Visual round reads of an entrant's Pokémon.
struct Condition {
	std::array<std::uint8_t, kCategories> stats{};  // the contest stats, by category
	std::uint8_t sheen = 0;
	std::uint16_t heldItem = 0;
};

// The condition value: the category's stat, plus half of the two neighbouring categories' stats and the sheen,
// times 110% with the category's scarf held or 105% with a neighbour's.
[[nodiscard]] int conditionValue(const Condition &c, std::uint8_t category);

// A theme's points for each accessory (contest_data.narc members 3-14, a byte per accessory).
inline constexpr std::size_t kAccessories = 100;
inline constexpr std::uint16_t kFirstThemeMember = 3;
inline constexpr std::uint8_t kThemes = 12;
using ThemePoints = std::array<std::uint8_t, kAccessories>;
[[nodiscard]] rom::Result<ThemePoints> readThemePoints(rom::Bytes member);

// The dress-up value: the theme's points summed over the accessories worn (at most 20; ids past the table fail).
inline constexpr std::size_t kWornAtMost = 20;
[[nodiscard]] rom::Result<int> dressUpValue(const ThemePoints &theme, std::span<const std::uint8_t> worn);

// The Visual score, 0-12: the rank's condition thresholds reached (0-8), plus 0 for no dress-up, else 1 and the
// rank's dress-up thresholds passed (0-3). `rank` is 0-3, or kLinkRank.
[[nodiscard]] int visualScore(std::uint8_t rank, int condition, int dressUp);

// Each entrant's score in each round, by Round; rounds the mode does not have are not read.
using Scores = std::array<std::array<std::int16_t, kEntrants>, kRounds>;

// Each entrant's total, summed over the rounds the mode has. A round's weight w by mode (in hundredths of a percent)
// gives each score s the points (s × (w / best) + 50) / 100; those as a whole percentage of the best points, times
// the round's share (w × 192 + 5000) / 10000, over 100.
[[nodiscard]] std::array<int, kEntrants> totals(std::uint8_t mode, const Scores &scores);

// Each entrant's place, 0 for first: by total, highest first; equal totals by the larger tie draw.
[[nodiscard]] std::array<std::uint8_t, kEntrants> places(const std::array<int, kEntrants> &totals,
														 const std::array<std::uint16_t, kEntrants> &ties);

// The stage's draws from the field generator, the one place the rounds take them (O229: the game also draws once a
// frame and for its cosmetics, between these). It starts from the word 250 left.
class Draws {
public:
	explicit Draws(std::uint32_t field) : field_{field} {}
	// Acting's effect 14: the next turn's positions, as draws r % 4, r % 3, r % 2 and r % 1 each take one of the
	// positions left, for entrants 0-3 in turn.
	[[nodiscard]] std::array<std::uint8_t, kEntrants> positions();
	// An Acting computer's choice: a draw for each of its four moves, then one for each of the three judges, which
	// break ties between equal totals.
	struct ChoiceDraws {
		std::array<std::uint16_t, 4> moves{};
		std::array<std::uint16_t, 3> judges{};
	};
	[[nodiscard]] ChoiceDraws choice();
	// An Acting computer's one more draw when its move pleases no judge: its low byte against the rank's odds of
	// avoiding the player's judge.
	[[nodiscard]] std::uint8_t avoidance();
	// A Dance turn's start: one draw for each computer dancer (entrants `humans` to 3), the high half seeding its own
	// generator; the humans' are 0.
	[[nodiscard]] std::array<std::uint16_t, kEntrants> danceSeeds(std::uint8_t humans);
	// The results' tie draws, one for each entrant in order.
	[[nodiscard]] std::array<std::uint16_t, kEntrants> ties();
	[[nodiscard]] std::uint32_t field() const { return field_.state; }

private:
	Lcg field_;
};

}  // namespace pt::sim::contest
