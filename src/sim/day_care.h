#pragma once

// The Day Care (script-commands/400-499.md, The Day Care): two slots that keep a party member and count the
// experience it gains, what the scripts read of them, and leaving and taking back.

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "sim/battle/data.h"
#include "sim/battle/state.h"
#include "sim/rng.h"

namespace pt::sim::day_care {

using rom::Error;
using rom::Result;

inline constexpr std::size_t kSlots = 2;
// A slot's Pokémon and the experience it has gained since it was left (save section 8 + 0xEC n + 0xE8).
struct Slot {
	battle::Battler pokemon{};
	std::uint32_t gained = 0;
	bool operator==(const Slot &) const = default;
};
// The slots, the first filled first, and the waiting egg's personality, 0 for none (section 8 + 0x1D8).
struct DayCare {
	std::array<std::optional<Slot>, kSlots> slots{};
	std::uint32_t egg = 0;
	bool operator==(const DayCare &) const = default;
};

// How well the two get on, a percent chance of an egg (the explainer's reading; tools/harness/script_day_care.py
// gives Ditto and a Pokémon of the same trainer kOneDittoSameTrainer). 0 with a slot empty, or with either in
// kNoEggsGroup, both Ditto, one Ditto and the other genderless, the same gender, a genderless one or no egg group in
// common; with one Ditto 20 or 50 by whether the trainers are the same; the same species 50 or 70, different ones 20
// or 50, the same trainer the lower.
inline constexpr std::uint16_t kDitto = 132;
inline constexpr std::uint8_t kNoEggsGroup = 15, kDittoGroup = 13;
inline constexpr std::uint8_t kSameSpeciesOtherTrainer = 70, kSameSpeciesSameTrainer = 50, kOtherSpeciesOtherTrainer = 50,
							  kOtherSpeciesSameTrainer = 20, kOneDittoOtherTrainer = 50, kOneDittoSameTrainer = 20;
[[nodiscard]] std::uint8_t compatibility(const DayCare &d, const battle::Data &data);
// 446's answer, the message for a compatibility: 70 → 0, 50 → 1, 20 → 2, 0 → 3, others 0.
[[nodiscard]] std::uint16_t compatibilityMessage(std::uint8_t compatibility);

// 366's answer: 1 with an egg waiting, else 0 with both slots empty, else the Pokémon left + 1.
[[nodiscard]] std::uint16_t count(const DayCare &d);

// A slot's level with its gained experience added, and the levels that adds (430); none for a species or growth rate
// the data does not have. The level stays at 100.
[[nodiscard]] std::optional<std::uint8_t> levelWithGain(const Slot &s, const battle::Data &data);
[[nodiscard]] std::optional<std::uint8_t> levelsGained(const Slot &s, const battle::Data &data);
// 426's price for taking a slot back: (levels gained + 1) × 100.
inline constexpr std::uint16_t kPricePerLevel = 100;
[[nodiscard]] constexpr std::uint16_t price(std::uint8_t levels) {
	return static_cast<std::uint16_t>((levels + 1u) * kPricePerLevel);
}

// 432: party member `member` goes into the first empty slot with nothing gained. Refused: no such member, or both slots
// filled (the game writes past them; its scripts check first).
[[nodiscard]] Result<void> leave(DayCare &d, std::vector<battle::Battler> &party, std::size_t member);
// 420: slot `slot` comes back to the end of the party and its species is returned. Below level 100 its experience
// gains the slot's; each level passed teaches its moves, the first move pushed out when all four are known, and the
// stats are worked out again with HP full and no status. Slot 1 then moves to slot 0 when that is empty. Refused: an
// empty slot, a full party, a species or growth rate the data does not have.
[[nodiscard]] Result<std::uint16_t> takeBack(DayCare &d, std::vector<battle::Battler> &party, std::size_t slot,
											 const battle::Data &data);

// One walking step (tools/harness/day_care_step.py, `confirmed`; the Everstone `likely`): each filled slot gains 1
// experience. With no egg waiting, both slots filled and slot 1's gain's low byte kRollByte after it, one field draw r
// gives an egg when compatibility > r × 100 / 0xFFFF; the egg's personality is one twister draw, or with the parent
// whose nature it keeps (the Ditto when one is, else the female) holding kEverstone and a field draw below
// kEverstoneDraw, twister draws until its nature (personality % 25) is that parent's and it is not 0, at most
// kEverstoneTries. A personality of 0 leaves no egg (`guess`).
inline constexpr std::uint32_t kRollByte = 0xFF;
inline constexpr std::uint16_t kEverstone = 229, kEverstoneDraw = 0x7FFF;
inline constexpr std::size_t kEverstoneTries = 2401;
inline constexpr std::uint32_t kNatures = 25;
void step(DayCare &d, Lcg &field, Twister &twister, const battle::Data &data);

}  // namespace pt::sim::day_care
