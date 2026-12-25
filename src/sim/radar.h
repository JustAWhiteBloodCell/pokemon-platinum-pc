#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>

#include "sim/encounter.h"
#include "sim/rng.h"

// The Poké Radar: its charge, the patches of grass it shakes and the chain (docs/re/encounters.md, The Poké Radar).
namespace pt::sim::radar {

inline constexpr std::uint8_t kFullCharge = 50;
inline constexpr std::size_t kPatches = 4, kBestChains = 3;

struct Patch {
	std::int32_t x = 0, z = 0;
	std::uint8_t kind = 0;  // 1: its slots 4, 5, 10 and 11 are the record's Radar species
	bool counts = false;    // on grass, and not left behind
	bool goesOn = false;    // carries the chain on
	bool shiny = false;
	bool operator==(const Patch &) const = default;
};

struct Chain {
	std::uint16_t length = 0;  // 0: none yet
	std::uint16_t species = 0;
	std::uint8_t level = 0, kind = 0;
	std::uint8_t place = 0;  // of the best three: where its links are written
	bool operator==(const Chain &) const = default;
};

struct Best {
	std::uint16_t species = 0, length = 0;
	bool operator==(const Best &) const = default;
};

struct Radar {
	std::uint8_t charge = 0;
	std::array<Best, kBestChains> best{};
	// The rest is not in the game's save.
	bool active = false;
	Chain chain{};
	std::array<Patch, kPatches> patches{};  // from the outer square to the inner one
	std::uint16_t shaking = 0;  // the frames since the patches were settled; 0 when their shakes are over
	bool operator==(const Radar &) const = default;
};

// How a patch shakes: by its kind, or as a shiny one of either.
enum class Shake : std::uint8_t { Kind0, Kind1, Shiny };
inline constexpr std::uint16_t kShakeStep = 2;                        // frames a step of its animation
inline constexpr std::array<std::uint16_t, 3> kShakeSteps{41, 25, 41};  // by Shake
[[nodiscard]] Shake shakeOf(const Patch &patch);

using IsGrass = std::function<bool(std::int32_t x, std::int32_t z)>;

// A step with the Radar among the key items.
void charge(Radar &radar);

// The four draws that place the patches round a tile. With none on grass the patches and the chain go, and it is false.
bool place(Radar &radar, Lcg &field, std::int32_t x, std::int32_t z, const IsGrass &isGrass);

// Each patch's own draws, after place(): `caught` if the battle before them ended in a catch.
void settle(Radar &radar, Lcg &field, bool caught);

// A frame of the shakes, which hold the player until the longest is over. False when none was left.
bool shake(Radar &radar);

// A step that starts from this tile: the patches out of reach of it go, and with the last the chain.
void walkedFrom(Radar &radar, std::int32_t x, std::int32_t z);

[[nodiscard]] std::optional<std::size_t> patchAt(const Radar &radar, std::int32_t x, std::int32_t z);

// The chain's Pokémon if the patch carries a chain on, else none: a slot is drawn for it.
[[nodiscard]] std::optional<WildEncounter> chained(const Radar &radar, const Patch &patch);

// What a battle on the patch does to the chain, `drawn` being its slot's Pokémon or chained()'s. Gives the Pokémon met,
// at the chain's level if it is the chain's species. A chain that another species ends takes the patches with it.
WildEncounter met(Radar &radar, const Patch &patch, const WildEncounter &drawn);

// The personality of a shiny patch's Pokémon, from 15 draws; `ids` is the trainer's two ids, one xor the other.
[[nodiscard]] std::uint32_t shinyPersonality(Lcg &field, std::uint16_t ids);

// The patches and the chain go; the charge and the best chains stay.
void clear(Radar &radar);

}  // namespace pt::sim::radar
