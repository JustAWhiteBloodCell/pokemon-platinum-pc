#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "frontier/state.h"
#include "rom/rom.h"
#include "script/runner.h"

// The Battle Arcade's board and its panels (docs/re/frontier-arcade.md, The board; The panels): what 195 draws and
// where its cursor stops, what 197 does with the landed panel, and the score 187 gives the battle.
namespace pt::frontier {

// The panels with a rule of their own; the others go by their class.
inline constexpr std::uint8_t kSwapPanel = 27;

// The board's tables, from overlay 108, and the panels' items, from overlay 104.
inline constexpr std::size_t kPanels = 32, kTimedPanels = 7, kPanelClasses = 4, kScoreRows = 5, kBoardSpeeds = 8,
							 kItemRounds = 3;
struct ArcadeTables {
	std::array<std::uint8_t, kPanels> setBits{};           // bit n: the panel is in the pool with n sets cleared
	std::array<std::uint8_t, kTimedPanels> battleBits{};   // bit n: with the streak mod 7 at n, for some panels
	std::array<std::array<std::uint8_t, kPanelClasses>, kScoreRows> weights{};  // each class's percentage
	std::array<std::uint8_t, kScoreRows - 1> scores{};     // the least score of rows 0-3
	std::array<std::uint8_t, kBoardSpeeds> stepFrames{};   // the cursor's frames a step
	std::array<std::vector<std::uint16_t>, kItemRounds> berries, items;  // panels 6 and 15's, 7 and 16's
	bool operator==(const ArcadeTables &) const = default;
};
// Refused: an overlay too short.
[[nodiscard]] rom::Result<ArcadeTables> readArcadeTables(const rom::Image &image);

// 195: the board opened from the work block, whose random flag, condition and "no effect" flag it clears: 34 draws of
// the field generator `seed`.
ArcadeBoard openBoard(ArcadeWork &w, std::uint32_t &seed, const ArcadeTables &tables);

// One frame of the board; true once it stopped, with the panel under the cursor in `w`. `stop` is the player's touch.
bool stepBoard(ArcadeBoard &board, ArcadeWork &w, bool stop, std::uint32_t &seed);

// 197: the landed panel applied. Refused: no panel landed, or a species with no types or abilities given.
script::Result<void> applyPanel(ArcadeWork &w, std::uint32_t &seed, const ArcadeTables &tables,
								const script::Input &input);

// 187: the battle taken back. Only the held items of the player's own copies stay (from the foe's side after panel 27);
// the copies are healed and the level panel 17 raised is gone. The score counts the side the player fought with.
void takeArcadeBattle(ArcadeWork &w, const FacilityFought &fought, bool won);

}  // namespace pt::frontier
