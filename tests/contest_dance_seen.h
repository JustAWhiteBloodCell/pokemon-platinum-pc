#pragma once

// The steps a Normal cool contest's Dance judged, in the order the game queued them (tools/harness/contest_dance.py):
// pass, frame, entrant, direction, grade, value, beat, and whether a lead's step. Entrant 0 is the player, pressing
// A (right) for 8 frames in every 64.

#include <array>
#include <cstdint>

namespace pt::test {

struct SeenStep {
	std::uint8_t pass;
	std::uint16_t frame;
	std::uint8_t entrant, direction, grade, value, beat;
	bool lead;
};
inline constexpr std::array<SeenStep, 96> kDanceSteps{{
	{0, 17, 3, 2, 0, 0, 2, true},
	{0, 31, 3, 2, 0, 0, 4, true},
	{0, 63, 3, 3, 1, 2, 8, true},
	{0, 130, 2, 2, 2, 4, 17, false},
	{0, 133, 0, 4, 2, 4, 18, false},
	{0, 138, 1, 2, 1, 2, 18, false},
	{0, 149, 2, 2, 0, 0, 20, false},
	{0, 152, 1, 2, 0, 0, 20, false},
	{0, 165, 0, 4, 2, 4, 22, false},
	{0, 179, 1, 3, 0, 0, 24, false},
	{0, 180, 2, 3, 0, 0, 24, false},
	{0, 197, 0, 4, 2, 4, 26, false},
	{1, 33, 3, 2, 1, 2, 4, true},
	{1, 48, 3, 2, 1, 2, 6, true},
	{1, 91, 3, 1, 0, 0, 12, true},
	{1, 148, 2, 2, 0, 0, 20, false},
	{1, 150, 0, 4, 2, 4, 20, false},
	{1, 151, 1, 2, 0, 0, 20, false},
	{1, 166, 2, 2, 0, 0, 22, false},
	{1, 168, 1, 2, 1, 2, 22, false},
	{1, 182, 0, 4, 2, 4, 24, false},
	{1, 207, 2, 1, 1, 2, 28, false},
	{1, 214, 0, 4, 2, 4, 28, false},
	{1, 214, 1, 1, 2, 4, 28, false},
	{2, 45, 2, 4, 0, 0, 6, true},
	{2, 61, 2, 4, 0, 0, 8, true},
	{2, 93, 2, 2, 1, 2, 12, true},
	{2, 142, 0, 4, 2, 4, 19, false},
	{2, 160, 3, 4, 2, 4, 21, false},
	{2, 167, 1, 4, 0, 0, 22, false},
	{2, 174, 0, 4, 2, 4, 23, false},
	{2, 177, 3, 4, 1, 2, 24, false},
	{2, 182, 1, 4, 0, 0, 24, false},
	{2, 206, 0, 4, 2, 4, 27, false},
	{2, 207, 3, 4, 2, 4, 28, false},
	{2, 214, 1, 4, 2, 4, 28, false},
	{3, 33, 2, 3, 1, 2, 4, true},
	{3, 48, 2, 3, 1, 2, 6, true},
	{3, 63, 2, 1, 1, 2, 8, true},
	{3, 127, 0, 4, 2, 4, 17, false},
	{3, 150, 1, 3, 0, 0, 20, false},
	{3, 152, 3, 3, 0, 0, 20, false},
	{3, 159, 0, 4, 2, 4, 21, false},
	{3, 164, 1, 3, 0, 0, 22, false},
	{3, 167, 3, 3, 0, 0, 22, false},
	{3, 178, 1, 1, 0, 0, 24, false},
	{3, 181, 3, 2, 2, 4, 24, false},
	{3, 191, 0, 4, 2, 4, 25, false},
	{4, 18, 1, 2, 1, 2, 2, true},
	{4, 78, 1, 2, 1, 2, 10, true},
	{4, 108, 1, 4, 1, 2, 14, true},
	{4, 135, 2, 2, 0, 0, 18, false},
	{4, 136, 3, 2, 0, 0, 18, false},
	{4, 152, 0, 4, 2, 4, 20, false},
	{4, 184, 0, 4, 2, 4, 24, false},
	{4, 197, 2, 4, 2, 4, 26, false},
	{4, 197, 3, 2, 0, 0, 26, false},
	{4, 216, 0, 4, 2, 4, 29, false},
	{4, 221, 3, 4, 2, 4, 29, false},
	{4, 228, 2, 4, 1, 2, 30, false},
	{5, 60, 1, 3, 0, 0, 8, true},
	{5, 78, 1, 3, 1, 2, 10, true},
	{5, 92, 1, 1, 0, 0, 12, true},
	{5, 137, 0, 4, 2, 4, 18, false},
	{5, 169, 0, 4, 2, 4, 22, false},
	{5, 175, 3, 3, 2, 4, 23, false},
	{5, 179, 2, 3, 0, 0, 24, false},
	{5, 190, 3, 3, 2, 4, 25, false},
	{5, 196, 2, 2, 2, 4, 26, false},
	{5, 201, 0, 4, 2, 4, 27, false},
	{5, 206, 3, 1, 2, 4, 27, false},
	{5, 212, 2, 1, 0, 0, 28, false},
	{6, 33, 0, 4, 1, 2, 4, true},
	{6, 65, 0, 4, 1, 2, 9, true},
	{6, 97, 0, 4, 0, 0, 13, true},
	{6, 147, 3, 1, 2, 4, 20, false},
	{6, 151, 2, 4, 0, 0, 20, false},
	{6, 154, 1, 4, 2, 4, 20, false},
	{6, 185, 3, 2, 2, 4, 25, false},
	{6, 191, 1, 2, 2, 4, 25, false},
	{6, 192, 2, 4, 2, 4, 26, false},
	{6, 213, 3, 4, 2, 4, 28, false},
	{6, 218, 1, 4, 0, 0, 29, false},
	{6, 222, 2, 4, 2, 4, 30, false},
	{7, 18, 0, 4, 1, 2, 2, true},
	{7, 50, 0, 4, 1, 2, 7, true},
	{7, 82, 0, 4, 0, 0, 11, true},
	{7, 136, 1, 4, 0, 0, 18, false},
	{7, 138, 2, 4, 1, 2, 18, false},
	{7, 138, 3, 4, 1, 2, 18, false},
	{7, 170, 2, 4, 1, 2, 23, false},
	{7, 173, 3, 1, 2, 4, 23, false},
	{7, 177, 1, 4, 2, 4, 24, false},
	{7, 199, 2, 4, 2, 4, 26, false},
	{7, 202, 1, 4, 0, 0, 27, false},
	{7, 206, 3, 4, 1, 2, 27, false},
}};
// The field generator's word as each lead's turn starts, and the Dance scores the game kept.
inline constexpr std::array<std::uint32_t, 4> kDanceTurnWords{0xFE24AC2A, 0x5D851B12, 0xF2959021, 0xE53E60D0};
inline constexpr std::array<int, 4> kDanceScores{8, 32, 28, 20};

}  // namespace pt::test
