#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "frontier/castle.h"
#include "rom/rom.h"

// The rules of the Battle Castle's two screens (docs/re/frontier-castle.md, The screens), 154's for the player's
// copies and 157's for the foe's three: what each choice costs in CP, what it needs and what it changes.
namespace pt::frontier {

// How a choice ended: done (and paid, when it costs), or refused, and why; a refused choice costs nothing.
enum class Bought : std::uint8_t { Done = 0, RankLow = 1, PointsShort = 2, NoEffect = 3, AtTop = 4 };

// 154's healing of one copy: its HP to full, its moves' PP to full, or both.
enum class Heal : std::uint8_t { Hp = 0, Pp = 1, Both = 2 };
// The three ranks, in the order of their records.
enum class CastleRank : std::uint8_t { Heal = 0, Rent = 1, Info = 2 };
// 157's choices on one foe: look at it, its level to 55 or to 45, its summary, its moves.
enum class FoeAction : std::uint8_t { Check = 0, Raise = 1, Lower = 2, Summary = 3, Moves = 4 };

// What 154's rental offers (frontier-castle.md, Rentals): held items and berries with their CP, from overlay 107's
// tables, and how many of each list the rental rank 1, 2 and 3 show.
struct Rental {
	std::uint16_t item = 0;
	std::uint16_t cost = 0;
	bool operator==(const Rental &) const = default;
};
inline constexpr std::size_t kCastleRanks = 3;
struct CastleRentals {
	std::vector<Rental> items, berries;
	std::array<std::uint16_t, kCastleRanks> itemsShown{}, berriesShown{};
	bool operator==(const CastleRentals &) const = default;
};
// Refused: an overlay too short, or a list shown longer than its table.
[[nodiscard]] rom::Result<CastleRentals> readCastleRentals(const rom::Image &image);
enum class RentalList : std::uint8_t { Berries = 0, Items = 1 };

// Refused, in this order: the healing rank below the choice's, the CP below its cost, a copy it does not change.
script::Result<Bought> castleHeal(script::ScriptState &s, const script::Input *in, CastleWork &w, std::size_t member,
								  Heal heal);
// Entry `entry` of a rental list to copy `member`, which loses any item it held. Refused: held items below rental rank
// 2, then the CP. An entry past the list the rank shows is an error.
script::Result<Bought> castleRent(script::ScriptState &s, const script::Input *in, CastleWork &w, std::size_t member,
								  RentalList list, std::size_t entry, const CastleRentals &rentals);
// A rank one higher. Refused at the rank's top, then for the CP.
script::Result<Bought> castleRankUp(script::ScriptState &s, const script::Input *in, std::uint8_t mode,
									CastleRank rank);
// A look, a summary or the moves are paid once a foe and free after; the moves need the information rank 2. The
// level's choice back towards 50 is paid as well; the one it is already at does nothing.
script::Result<Bought> castleFoeAction(script::ScriptState &s, const script::Input *in, CastleWork &w, std::size_t foe,
									   FoeAction action);

}  // namespace pt::frontier
