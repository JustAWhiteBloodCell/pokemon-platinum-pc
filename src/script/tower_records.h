#pragma once

#include <array>
#include <cstdint>
#include <string_view>

#include "script/runner.h"
#include "script/tower.h"

// The Battle Tower's records, which field command 477 and the Frontier's 132 share (script-commands/400-499.md,
// Command 477; frontier-scripts.md, The Battle Tower's 132): the points record of save section 23 + 0x954, the
// Frontier records of section 23, and the set's end.
namespace pt::script {

using TowerPoints = std::array<std::uint8_t, kTowerPointsBytes>;
// The points record's fields: the run counter, the rank, the day's seed, the flags (bit 8 + mode: a streak runs) and
// one counter of sets played a mode (mode 6 shares mode 5's).
inline constexpr std::size_t kPointsRank = 3, kPointsDaySeed = 4, kPointsFlags = 8, kPointsCounters = 0xA;
inline constexpr unsigned kStreakRunsBit = 8;

// The points record as this step left it; `who` names the asker when no save gives it.
Result<TowerPoints> towerPointsOf(const ScriptState &s, const Input &in, std::string_view who);
// The same, made the state's to change.
Result<TowerPoints *> towerPointsToWrite(ScriptState &s, const Input &in, std::string_view who);
// The mode's counter of sets played, and whether a streak runs in it.
std::uint16_t setsPlayedOf(const TowerPoints &p, std::uint8_t mode);
bool streakRuns(const TowerPoints &p, std::uint8_t mode);

// Frontier record `id` (below 100) as this step left it.
Result<std::uint16_t> frontierRecordOf(const ScriptState &s, const Input &in, std::uint8_t id, std::string_view who);

// The set's end: lost (477 37, 132 0x25) or won (477 38, 132 0x26).
Result<void> endTowerSet(ScriptState &s, const Input &in, TowerWork &w, bool won, std::string_view who);
// 477 39 and 132 0x27: the challenge record kept from W, marked saved.
void keepTowerChallenge(ScriptState &s, const TowerWork &w);
// 477 14: a set left unsaved. R gets the challenge record's mode; outside mode 5 the mode's streak ends (its bit,
// counter and current streak cleared), and outside modes 4-6 the day's seed steps and the record's generator follows.
Result<std::uint16_t> forfeitTowerSet(ScriptState &s, const Input &in, std::string_view who);
// 477 9: a lost link-room set. With flag bit 4 the counter (+ 2) gains 1, else it is 1 and the bit set; then above
// rank 1, a counter at the rank's limit takes the rank down 1 and clears the counter and the bit. Gives 1 when it did.
Result<std::uint16_t> loseTowerRank(ScriptState &s, const Input &in, std::string_view who);
// 477 54: a won link-room set. Clears flag bit 4; below rank 10 the rank gains 1. W + 0x10 gets bit 4 at rank 10 or
// from rank 5. Gives 1 when the rank went up.
Result<std::uint16_t> winTowerRank(ScriptState &s, const Input &in, TowerWork &w, std::string_view who);
// `points` battle points added to the player's (at most 9,999), and to game record 0x44, past the cap too.
Result<void> addBattlePoints(ScriptState &s, const Input &in, std::uint16_t points, std::string_view who);
// 132 0x2E: the set's battle points, added to the player's; gives them.
Result<std::uint16_t> giveSetPoints(ScriptState &s, const Input &in, const TowerWork &w, std::string_view who);

}  // namespace pt::script
