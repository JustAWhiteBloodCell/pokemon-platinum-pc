#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

// The Battle Tower's field command 477's cases (script-commands/400-499.md, Command 477): which the engine plays, so
// that pt_story can refuse the others by their case.
namespace pt::script {

enum class TowerCase : std::uint16_t {
	SaveReturn = 5,   // the return point into save section 6's record 3, and flag 0x966
	ClearReturn = 6,  // flag 0x966 cleared
	NoBlock = 100,    // 1 when there is no work block
};

// The cases the game's switch leaves empty, and its last case: these and any case past it give 0.
inline constexpr std::array<std::uint16_t, 23> kEmptyTowerCases{0,    7,    13,   17,   18,   19,   20,   21,
																 22,   23,   24,   25,   26,   27,   28,   29,
																 33,   34,   36,   40,   42,   44,   46};
inline constexpr std::uint16_t kLastTowerCase = 0x3A;

constexpr bool towerCaseEmpty(std::uint16_t s) {
	return (s > kLastTowerCase && s != static_cast<std::uint16_t>(TowerCase::NoBlock)) ||
		   std::ranges::contains(kEmptyTowerCases, s);
}

// Whether the engine plays case `s`.
constexpr bool towerCaseMade(std::uint16_t s) {
	return towerCaseEmpty(s) || s == static_cast<std::uint16_t>(TowerCase::SaveReturn) ||
		   s == static_cast<std::uint16_t>(TowerCase::ClearReturn) || s == static_cast<std::uint16_t>(TowerCase::NoBlock);
}

}  // namespace pt::script
