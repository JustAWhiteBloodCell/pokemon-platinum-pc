#pragma once

// The contest's entrants (docs/re/script-commands/200-299.md, The Contest Hall): the table of computer entrants and
// how 250 picks three of them.

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include "rom/bytes.h"
#include "rom/rom.h"

namespace pt::script {

// One computer entrant, a record of contest_data.narc member 0.
struct ComputerEntrant {
	std::uint16_t look = 0;  // a people look, which 266 gives
	std::uint16_t nickname = 0, trainer = 0;  // entries of message bank 205 (`contestNameBank`)
	std::uint16_t flags = 0;  // the rank, category, mode and kind bits that decide where it enters, and its flash bit
	std::uint8_t place = 0;  // +0x2E, which 267 gives before the stage
	std::array<std::uint16_t, 4> moves{};  // its Pokémon's, for Acting
	std::array<std::uint8_t, 5> stats{};  // cool, beauty, cute, smart, tough, for Visual
	std::uint8_t sheen = 0;
	std::array<std::uint8_t, 12> designs{};  // +0x22: by stage set, its dress-up design (member 2's record)
	bool operator==(const ComputerEntrant &) const = default;
};
inline constexpr std::size_t kComputerEntrantBytes = 0x30;
inline constexpr std::uint16_t kContestEntrantsMember = 0;  // contest_data.narc's member

[[nodiscard]] rom::Result<std::vector<ComputerEntrant>> readContestEntrants(rom::Bytes member);

inline constexpr std::uint8_t kContestRanks = 4;
// Practice contests (modes 3, 5 and 7); 4, 6 and 8 are link modes, 0-2 the others.
[[nodiscard]] constexpr bool practiceMode(std::uint8_t mode) { return mode == 3 || mode == 5 || mode == 7; }
[[nodiscard]] constexpr bool linkMode(std::uint8_t mode) { return mode == 4 || mode == 6 || mode == 8; }
// Bits 14-15 of an entrant's flags: its skill 0-3 in Acting's rules.
[[nodiscard]] constexpr std::uint8_t skillOf(const ComputerEntrant &e) { return static_cast<std::uint8_t>(e.flags >> 14 & 3); }
// Bit 14 of an entrant's flags, which picks its camera flashes' list (273).
[[nodiscard]] constexpr bool flashBit(const ComputerEntrant &e) { return (e.flags >> 14 & 1) != 0; }
// The frames from 273's flashes starting to 274 letting the script go on, for a rank and flash bit: 2 frames for
// each of the list's delays, 12 for each flash, and 2; at rank 3 one more, measured and not explained.
[[nodiscard]] std::uint16_t flashFrames(std::uint8_t rank, bool bit);
// Whether a flash comes, with its sound, on the frame that leaves `left` of them: as each delay ends.
[[nodiscard]] bool flashes(std::uint8_t rank, bool bit, std::uint16_t left);
inline constexpr std::uint16_t kFlashSound = 0x5F8;

// What a contest asks of its entrants. `late` is the Hall of Fame flag and the National Pokédex together, which let
// entrants of kinds 2 and 3 in and keep kind 1 out.
struct ContestRules {
	std::uint8_t rank = 0, category = 0, mode = 0;
	bool late = false;
};

// Whether an entrant enters a contest by its flags: bits 0-2 the rank, bit 3 + category, bit 8 for the link modes,
// bit 9 for practice (neither for the others), and bits 10-11 its kind.
[[nodiscard]] bool entersContest(const ComputerEntrant &e, const ContestRules &rules);

// The three entrants' rows for records 1-3, in that order, drawn as 250 does with `draw` (the field generator's
// high half): for each record a draw r % n over the entrants left, taking that one; a kind-3 entrant is not taken
// and the record drawn again. With kind-3 entrants, one is kept aside first (a draw over them) and put in record 1 + a
// last draw r % 3. Fails when fewer than three enter, where the game stops.
[[nodiscard]] rom::Result<std::array<std::uint16_t, 3>> pickEntrants(std::span<const ComputerEntrant> table,
																	 const ContestRules &rules,
																	 const std::function<std::uint16_t()> &draw);

}  // namespace pt::script
