#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "formats/species.h"
#include "rom/rom.h"
#include "sim/evolution_state.h"
#include "sim/form.h"
#include "sim/wild.h"

// Evolution (docs/re/evolution.md): which member that gained a level, or was given an item, evolves and into what, and
// what the change writes. The scene drives it: begin, then stop, or change, offer and answer, and finish.
namespace pt::sim::evolution {

using rom::Result;

// The methods of evo.narc's entries (evolution.md, The methods).
enum class Method : std::uint8_t {
	None,
	Friendship,
	FriendshipByDay,
	FriendshipByNight,
	Level,
	Trade,
	TradeHolding,
	Item,
	LevelAttackAbove,
	LevelAttackEqual,
	LevelAttackBelow,
	LevelPersonalityLow,
	LevelPersonalityHigh,
	LevelAndCopy,
	Copy,
	Beauty,
	ItemMale,
	ItemFemale,
	HoldingByDay,
	HoldingByNight,
	KnowsMove,
	BesideSpecies,
	LevelMale,
	LevelFemale,
	MagneticPlace,
	MossPlace,
	IcePlace,
};
inline constexpr std::size_t kMethods = 27;

// Zones with a value of their own, which MagneticPlace, MossPlace and IcePlace compare with their own number
// (evolution.md, The place).
inline constexpr rom::CodeTable kPlacesTable{std::nullopt, 0xE5FC8};
inline constexpr std::size_t kPlaces = 21;
struct Place {
	std::uint16_t zone = 0, value = 0;
};

struct Rules {
	std::vector<std::vector<formats::Evolution>> species;  // by species, in stored order
	std::array<Place, kPlaces> places{};
};
[[nodiscard]] Result<Rules> readRules(const rom::Image &image, std::size_t speciesCount);

inline constexpr std::uint8_t kFriendshipNeeded = 220;
inline constexpr std::uint8_t kNightFrom = 20, kNightUntil = 4;  // hours
inline constexpr std::uint8_t kNoEvolutionHold = 0x40;           // the hold effect that prevents it

// Where and when the check is made.
struct Moment {
	std::uint16_t zone = 0;
	std::uint8_t hour = 0;
};
// The first of member `member`'s entries that holds, by the methods a level can bring; none for an egg, or a member
// that holds an item of kNoEvolutionHold. `beauty` is the member's.
[[nodiscard]] std::optional<formats::Evolution> due(const Rules &rules, const battle::Data &data,
													std::span<const battle::Battler> party, std::size_t member,
													std::uint8_t beauty, Moment moment);

// The first of member `member`'s entries that `item` used on it brings; none for an egg. What it holds does not matter.
[[nodiscard]] std::optional<formats::Evolution> dueWithItem(const Rules &rules, const battle::Data &data,
															std::span<const battle::Battler> party, std::size_t member,
															std::uint16_t item);

// After a battle, and after each member's scene: takes the members that gained a level (State::levelled), lowest slot
// first, until one evolves, and puts it in State::evolving. `beauties` by member; one past its end is 0. Returns
// whether one does. Does nothing while one evolves.
bool begin(wild::State &state, const Rules &rules, const battle::Data &data, std::span<const std::uint8_t> beauties,
		   Moment moment);

// `item` used on member `member` from the bag: puts it in State::evolving if the item makes it evolve, and returns
// whether it does. The item is the caller's to take. Does nothing while a member evolves.
bool beginWithItem(wild::State &state, const Rules &rules, const battle::Data &data, std::size_t member,
				   std::uint16_t item);

// Whether the player may stop it: not one an item brings.
[[nodiscard]] bool stoppable(const Evolving &evolving);
// The player stopped it: nothing of the member changes.
void stop(wild::State &state);

// The member takes the new species: its record's ability, types and stats, its HP up by as much as its maximum, its
// caught and seen bits, and without a nickname of its own (`named`) the new species' name. Refused: no member
// evolving, one that has changed, no record of the species.
[[nodiscard]] Result<void> change(wild::State &state, const battle::Data &data, const form::Records &forms, bool named);

struct Offer {
	std::uint16_t move = 0;
	bool learnt = false;  // it took an empty slot; else it waits for answer()
	bool operator==(const Offer &) const = default;
};
// The next move the new species learns at exactly the member's level, in the learnset's order, known ones passed over:
// in an empty slot at once, or with four moves waiting for answer(). None when no move is left. Refused: no member
// that has changed, a move that waits, a move or learnset the data does not have.
[[nodiscard]] Result<std::optional<Offer>> offer(wild::State &state, const battle::Data &data);
// The move that waits takes `slot`, or is given up with none. Refused: no move waits, a slot past the fourth.
[[nodiscard]] Result<void> answer(wild::State &state, const battle::Data &data, std::optional<std::uint8_t> slot);

// The scene's end: the item of HoldingByDay and HoldingByNight is used up; after LevelAndCopy, with a Poké Ball in the
// bag and a free place in the party, a copy of the member in Copy's species joins it, for one ball. Refused: no member
// that has changed, a move that waits, no record of the copy's species.
[[nodiscard]] Result<void> finish(wild::State &state, const Rules &rules, const wild::World &world,
								  const form::Records &forms);

// The species `b` had when play began, by the evolutions made since: its own when it has not evolved.
[[nodiscard]] std::uint16_t firstSpecies(std::span<const Evolved> evolved, const battle::Battler &b);
// Whether `b` is a copy LevelAndCopy left since play began.
[[nodiscard]] bool isCopy(std::span<const Evolved> evolved, const battle::Battler &b);

}  // namespace pt::sim::evolution
