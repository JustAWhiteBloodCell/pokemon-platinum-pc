#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "formats/encounters.h"
#include "sim/battle/state.h"
#include "sim/encounter.h"
#include "sim/rng.h"

// Fishing's course from a rod's use to its end (docs/re/field-movement.md, Fishing). The caller has the Pokémon built
// as the rod is used, plays the sounds, shows the line and begins the battle.
namespace pt::sim::fishing {

enum class Rod : std::uint8_t { Old, Good, Super };
inline constexpr std::size_t kRods = 3;
// The rod that `item` is, if it is one.
[[nodiscard]] std::optional<Rod> rodOf(std::uint16_t item);

enum class Stage : std::uint8_t {
	Casting,  // to the wait's draw, or with nothing hooked to the line
	Waiting,  // for the bite
	Biting,   // the "!" shows: a press lands the Pokémon
	Reeling,  // a press in time
	Telling,  // the line shows, until the caller says it is closed
	Packing,  // the rod goes away, then the player is free or the battle begins
};
enum class End : std::uint8_t { Nothing, Late, Early, Landed };

// Whether a rod can be used where the player stands.
enum class Check : std::uint8_t { Allowed, Companion, NotInZone, NotHere };

struct Cast {
	Rod rod = Rod::Old;
	Stage stage = Stage::Casting;
	End end = End::Nothing;    // from Telling on
	std::uint16_t frames = 0;  // of the stage
	std::uint16_t wait = 0;    // Waiting's length
	std::optional<battle::Battler> hooked;
	bool operator==(const Cast &) const = default;
};

// The draws of a rod's use for the zone's record: whether anything bites, then the slot and the level. A rate of 0
// draws nothing.
[[nodiscard]] std::optional<WildEncounter> bite(Lcg &field, const formats::EncounterRecord &record, Rod rod);

enum class Event : std::uint8_t { None, Thrown, Bitten, Told, Over };
// The next frame, with A pressed on it or not. After Told the caller shows `end`'s line, and calls `closed` once it is
// read; after Over the cast is done.
[[nodiscard]] Event step(Cast &cast, Lcg &field, bool press);
void closed(Cast &cast);
// Which of the four pictures a way the player shows, the rod back (0 and 1) or over the water (2 and 3); none before the
// rod is out, when the player still looks as usual.
inline constexpr std::size_t kRodPictures = 4;
[[nodiscard]] std::optional<std::size_t> rodPicture(const Cast &cast);
// The frames since the "!" rose, while it shows.
[[nodiscard]] std::optional<std::uint32_t> marked(const Cast &cast);

}  // namespace pt::sim::fishing
