#pragma once

// The Day Care's egg (script-commands/400-499.md, Command 425): the data it is built from, read from the ROM, and the
// building, from the two slots and the waiting egg's personality.

#include <array>
#include <cstdint>
#include <vector>

#include "fs/tree.h"
#include "rom/rom.h"
#include "sim/day_care.h"

namespace pt::sim::day_care {

// Overlay 5's tables (the explainer's reading): 9 rows of {baby, incense, other}, and the egg moves, u16 words where
// a species' list starts with the species + kEggMovesMark and runs to the next word above it.
inline constexpr rom::CodeTable kIncenseTable{5, 0x291EC};  // 0x021F9F6C in RAM
inline constexpr rom::CodeTable kEggMovesTable{5, 0x29222};  // 0x021F9FA2
inline constexpr std::size_t kIncenseRows = 9, kEggMovesWords = 0x775, kEggMovesRead = 16;
inline constexpr std::uint16_t kEggMovesMark = 20000;
struct IncenseRow {
	std::uint16_t baby = 0, incense = 0, other = 0;
	bool operator==(const IncenseRow &) const = default;
};
struct EggData {
	std::vector<std::uint16_t> preEvolution;  // by species, 0 for none (evo.narc, read backwards)
	std::array<IncenseRow, kIncenseRows> incense{};
	std::vector<std::uint16_t> eggMoves;  // the table's words
	std::array<std::uint16_t, 100> machineMoves{};  // by TM and HM, items 328-427
};
[[nodiscard]] Result<EggData> readEggData(const rom::Image &image, const fs::Tree &tree,
										  const std::array<std::uint16_t, 100> &machineMoves, std::size_t speciesCount);
// The incense rows and egg moves from their tables' bytes. Refused: a short table.
[[nodiscard]] Result<std::array<IncenseRow, kIncenseRows>> readIncense(rom::Bytes bytes);
[[nodiscard]] Result<std::vector<std::uint16_t>> readEggMoves(rom::Bytes bytes);
// The species' egg moves: the words after its mark, at most kEggMovesRead, to the next mark.
[[nodiscard]] std::vector<std::uint16_t> eggMovesOf(const EggData &egg, std::uint16_t species);

// The species an egg hatches as (the explainer's reading, `likely`): the mother's first stage (the female, or the one
// that is not Ditto); Nidoran♀ and Illumise give Nidoran♂ and Volbeat when the personality has kOtherHalf; Manaphy
// gives Phione; a baby of an incense row whose incense neither parent holds gives the row's other species.
inline constexpr std::uint32_t kOtherHalf = 0x8000;
inline constexpr std::uint16_t kNidoranFemale = 29, kNidoranMale = 32, kIllumise = 314, kVolbeat = 313,
							   kManaphy = 490, kPhione = 489, kPichu = 172, kLightBall = 236, kVoltTackle = 344;
inline constexpr std::uint16_t kDayCarePlace = 2000;  // the egg's place (`guess`: the Day Care couple)

// 425's egg (the explainer's reading, `likely`): the species above at level 1 with the waiting personality, IVs from
// two field draws, then three stats (draws % 6, % 5, % 4 of those left) each from slot r % 2 of three more draws;
// friendship the species' egg cycles, the mother's form, the player's trainer id. Moves: level 1's, then the father's
// egg moves, his moves a TM or HM teaches that the species can learn, the moves both parents know that the species
// learns at any level, and Volt Tackle for a Pichu when a parent holds a Light Ball; each into the first empty slot,
// or pushing out the first when four are known, none known twice. Refused: no egg waiting, a slot empty, a species the
// data does not have.
[[nodiscard]] Result<battle::Battler> makeEgg(const DayCare &d, Lcg &field, std::uint32_t trainerId,
											  const battle::Data &data, const EggData &egg);

}  // namespace pt::sim::day_care
