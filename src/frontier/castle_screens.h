#pragma once

#include <cstddef>
#include <cstdint>

#include "frontier/castle.h"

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

// Refused, in this order: the healing rank below the choice's, the CP below its cost, a copy it does not change.
script::Result<Bought> castleHeal(script::ScriptState &s, const script::Input *in, CastleWork &w, std::size_t member,
								  Heal heal);
// A rank one higher. Refused at the rank's top, then for the CP.
script::Result<Bought> castleRankUp(script::ScriptState &s, const script::Input *in, std::uint8_t mode,
									CastleRank rank);
// A look, a summary or the moves are paid once a foe and free after; the moves need the information rank 2. The
// level's choice back towards 50 is paid as well; the one it is already at does nothing.
script::Result<Bought> castleFoeAction(script::ScriptState &s, const script::Input *in, CastleWork &w, std::size_t foe,
									   FoeAction action);

}  // namespace pt::frontier
