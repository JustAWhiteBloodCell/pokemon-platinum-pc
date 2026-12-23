#pragma once

#include <array>
#include <cstdint>

#include "script/runner.h"
#include "script/state.h"
#include "frontier/state.h"

// The Battle Factory's rules (docs/re/frontier-factory.md) on its work block, frontier::FactoryWork.
namespace pt::frontier {

// Frontier command 103's cases (frontier-factory.md, 103's cases).
enum class FactoryCase : std::uint8_t {
	Keep7 = 0,
	Streak = 4,
	RaiseStreak = 5,
	Reset = 7,
	SaveKind2 = 10,
	NextBattle = 14,
	FoeSpecies = 15,
	FoeMove = 16,
	FoesType = 18,
	SetsCleared = 19,
	FoeLook = 20,
	SaveKind1 = 21,
	SetWon = 22,
	Battle = 23,
	LinkFlag = 24,
	LinkFlag2 = 26,
	LinkSend = 27,
	Multi = 28,
	Mode = 29,
	Tint = 30,
	LightsOn = 31,
	LightsOff = 32,
	LoadFoes = 33,
	PartyNames = 34,
	SetPoints = 35,
	Traded = 36,
	LeaderNext = 37,
	MultiParty = 38,
	RebuildFoes = 39,
	RebuildRentals = 40,
	Visited = 41,
};

// 93 0's new set on `work` (frontier-factory.md, A new set), every draw from the field generator `seed`: the 14
// trainers, the six rentals with their records and the shuffle of slots 4 and 5, then the first foe's three.
// Refused: a set id past `data`'s sets.
script::Result<void> newFactorySet(FactoryWork &work, std::uint32_t &seed, const script::Input::FacilitySets &data);

// 100's next foe (frontier-factory.md, Between battles): the beaten foe's set ids become the first three of
// `work.rentals`, the swap's offer; then three picks for the trainer of `work.battle` as a new set's foes, also
// avoiding the species and items of the player's party and of the beaten foe's.
script::Result<void> nextFactoryFoe(FactoryWork &work, std::uint32_t &seed, const script::Input::FacilitySets &data);

// The Factory's save (frontier-factory.md, The save), by the kind 103 asks for: 22's after a set won, 21's and 10's.
// Each writes the last streak and trades records of the work block's rule and the challenge record; a set won and
// 21 also keep the best of each.
enum class FactorySave : std::uint8_t { SetWon = 0, Kept = 1, LastOnly = 2 };
script::Result<void> saveFactory(script::ScriptState &s, const script::Input *in, const FactoryWork &w,
								 FactorySave kind);

}  // namespace pt::frontier
