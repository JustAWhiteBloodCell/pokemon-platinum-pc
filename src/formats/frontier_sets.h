#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "rom/rom.h"

// The Battle Frontier's trainers and Pokémon sets (docs/re/frontier-sets.md): battle/b_pl_tower/pl_btdtr.narc, one
// trainer a member (a class and the sets it may use), and pl_btdpm.narc (the Hall's pl_bsdpm.narc the same way), one
// 16-byte set a member.
namespace pt::formats::frontier {

using rom::Bytes;
using rom::Result;

inline constexpr std::size_t kSetBytes = 16, kSetMoves = 4;

struct FacilityTrainer {
	std::uint16_t trainerClass = 0;
	std::vector<std::uint16_t> sets;

	bool operator==(const FacilityTrainer &) const = default;
};

struct FacilitySet {
	std::uint16_t species = 0;
	std::uint8_t form = 0;
	std::array<std::uint16_t, kSetMoves> moves{};
	std::uint8_t effortStats = 0;  // bit n: stat n gets effort values
	std::uint8_t nature = 0;
	std::uint16_t item = 0;

	bool operator==(const FacilitySet &) const = default;
};

// One trainer member: u16 class, u16 n, n u16 set ids; padding after them is allowed.
Result<FacilityTrainer> readFacilityTrainer(Bytes data);
// One set member, exactly kSetBytes long.
Result<FacilitySet> readFacilitySet(Bytes data);

}  // namespace pt::formats::frontier
