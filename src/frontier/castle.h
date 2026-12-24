#pragma once

#include <cstdint>

#include "frontier/state.h"
#include "script/runner.h"
#include "script/state.h"

// The Battle Castle's rules (docs/re/frontier-castle.md) on its work block, frontier::CastleWork, and its records.
namespace pt::frontier {

// The Castle's records for a mode, u16 records of save section 23 from its base (frontier-castle.md, The records).
enum class CastleRecord : std::uint8_t {
	Best = 0,
	Streak = 1,
	Points = 2,
	PointsUsed = 3,
	PointsAtBest = 4,
	HealRank = 5,
	RentRank = 6,
	InfoRank = 7,
};
inline constexpr std::uint8_t kCastleModes = 2;  // single and double; the modes with a partner are not made

script::Result<std::uint16_t> castleRecord(const script::ScriptState &s, const script::Input *in, std::uint8_t mode,
										   CastleRecord r);
script::Result<void> setCastleRecord(script::ScriptState &s, std::uint8_t mode, CastleRecord r, std::uint16_t v);

// 151's new challenge in `mode` with party slots `slots`: the work block, the streak and CP kept when the save's bit
// says the streak goes on, else both 0 and the ranks 1; then 10 CP. The slots' copies (Input::facilityParty) lose
// their held items. Refused: a slot past the party, an egg, or no party given.
script::Result<CastleWork> newCastle(script::ScriptState &s, const script::Input *in, std::uint8_t mode,
									 const std::array<std::uint8_t, kCastleTeam> &slots);

// 160 10, before the game is saved in a Rest: the streak record and the challenge record (frontier-castle.md, The saved
// challenge), marked saved. 160 9 tells whether it is.
void keepCastle(script::ScriptState &s, const CastleWork &w);
bool castleKept(const script::ScriptState &s);

// 151's challenge as the challenge record keeps it: the mode, battle and slots, the streak from its record and the
// party's copies as a new challenge makes them.
script::Result<CastleWork> resumeCastle(const script::ScriptState &s, const script::Input *in);

// 152's part of a resume: the copies' HP, PP, status and items, the trainers and the foe's sets. The members built from
// the sets take draws from `seed`, and 159 draws the foe that is fought.
script::Result<void> resumeCastleSet(CastleWork &w, const script::ScriptState &s, std::uint32_t &seed,
									 const script::Input::FacilitySets &data);

// 152 0's set: the 14 trainers, then the first foe's three; every draw from the field generator `seed`.
script::Result<void> newCastleSet(CastleWork &w, std::uint32_t &seed, const script::Input::FacilitySets &data);

// The PP the award counts from (152 0, 160 28): the copies' PP now.
void notePp(CastleWork &w);

// 160 27, the CP for a battle won (frontier-castle.md, Castle Points): each copy standing 3, and 3 more at full HP,
// 2 at half (the most HP halved, rounded down) or more, else 1; 1 with no status; 8, 6 or 4 for the team's PP used
// up to 5, 10 or 15; 7 a foe raised; at least 1. A fainted copy sets `w.fainted`. The CP rise by it, at most 9999;
// returns it.
script::Result<std::uint16_t> awardCastlePoints(script::ScriptState &s, const script::Input *in, CastleWork &w);

// 160 28, after each battle won or passed: a fainted copy at 1 HP, no copy with a status, the PP noted and the
// foe's screen's marks cleared.
void afterCastleBattle(CastleWork &w);

// 159's next foe: the three of the trainer of `w.battle`.
script::Result<void> nextCastleFoe(CastleWork &w, std::uint32_t &seed, const script::Input::FacilitySets &data);

// CP spent (167, 160 33): the CP less `amount`, at least 0; the CP used more, at most 9999.
script::Result<void> spendCastlePoints(script::ScriptState &s, const script::Input *in, std::uint8_t mode,
									   std::uint16_t amount);

// The records' store (160 21 and 22): the streak, the best streak and the CP at it, and the save's bit from
// `w.setWon`.
script::Result<void> storeCastle(script::ScriptState &s, const script::Input *in, const CastleWork &w);

}  // namespace pt::frontier
