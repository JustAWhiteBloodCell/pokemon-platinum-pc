#pragma once

#include <array>
#include <cstdint>

#include "frontier/state.h"
#include "script/runner.h"
#include "script/state.h"

// The Battle Arcade's rules (docs/re/frontier-arcade.md) on its work block, frontier::ArcadeWork, and its records.
namespace pt::frontier {

// The Arcade's records for a mode, u16 records of save section 23 (frontier-arcade.md, The records).
enum class ArcadeRecord : std::uint8_t { Best = 0, Streak = 1 };
inline constexpr std::uint8_t kArcadeModes = 2;  // single and double; the modes with a partner are not made

script::Result<std::uint16_t> arcadeRecord(const script::ScriptState &s, const script::Input *in, std::uint8_t mode,
										   ArcadeRecord r);

// 184's new challenge in `mode` with party slots `slots`: the streak kept when the save's bit says it goes on, else
// 0; the sets cleared from it; the board's speed 3. The slots' copies (Input::facilityParty) lose their held items,
// which are noted. Refused: a slot past the party, an egg, or no party given.
script::Result<ArcadeWork> newArcade(const script::ScriptState &s, const script::Input *in, std::uint8_t mode,
									 const std::array<std::uint8_t, kArcadeTeam> &slots);

// 191 10, before the game is saved in a Rest: the streak record and the challenge record (frontier-arcade.md, The saved
// challenge), marked saved; the saves of 191 21 and 22 keep it too.
void keepArcade(script::ScriptState &s, const ArcadeWork &w);

// 184's challenge as the challenge record keeps it: the mode, battle, speed, random flag and slots, the streak from its
// record and the party's copies as a new challenge makes them.
script::Result<ArcadeWork> resumeArcade(const script::ScriptState &s, const script::Input *in);

// 185's part of a resume: the copies' held items, the trainers and the foe's sets, whose members no battle uses (190
// draws the next foe).
void resumeArcadeSet(ArcadeWork &w, const script::ScriptState &s);

// 185 0's set: the 14 trainers, then the first foe's three, every draw from the field generator `seed`; then the
// board's speed by the sets cleared.
script::Result<void> newArcadeSet(ArcadeWork &w, std::uint32_t &seed, const script::Input::FacilitySets &data);

// 190's next foe: the three of the trainer of `w.battle`.
script::Result<void> nextArcadeFoe(ArcadeWork &w, std::uint32_t &seed, const script::Input::FacilitySets &data);

// The save of 191 21 and 22: the streak, the best streak when beaten, and the save's bit from `w.setWon`.
script::Result<void> storeArcade(script::ScriptState &s, const script::Input *in, const ArcadeWork &w);

// 191 45: the set's battle points, by the sets cleared (already raised by 191 22); 20 for Dahlia's sets.
std::uint16_t arcadeSetPoints(const ArcadeWork &w);

}  // namespace pt::frontier
