// The turns the player makes under the Escape Rope, Dig, Teleport and Fly, frame by frame (field-movement.md).
#pragma once

#include <array>
#include <cstdint>

#include "sim/field_motion.h"

namespace pt::sim {

// The Escape Rope's spin (field-menus.md, Escape Rope): from each frame on, counting the A on USE as 1, the player
// faces the way given, as the harness saw it (tools/harness/bag_use_rope.py); its sound starts on kRopeSoundFrame.
// After the warp the player faces the escape location's way.
struct SpinStep {
	std::uint16_t frame = 0;
	Facing facing = Facing::Down;
};
inline constexpr std::array<SpinStep, 51> kRopeSpin{{
	{108, Facing::Down}, {118, Facing::Left}, {128, Facing::Up}, {138, Facing::Right}, {148, Facing::Down},
	{154, Facing::Left}, {160, Facing::Up}, {166, Facing::Right}, {172, Facing::Down}, {174, Facing::Left},
	{176, Facing::Up}, {178, Facing::Right}, {180, Facing::Down}, {182, Facing::Left}, {184, Facing::Up},
	{186, Facing::Right}, {190, Facing::Up}, {192, Facing::Right}, {194, Facing::Down}, {196, Facing::Left},
	{200, Facing::Up}, {202, Facing::Right}, {204, Facing::Down}, {206, Facing::Left}, {210, Facing::Up},
	{212, Facing::Right}, {214, Facing::Down}, {216, Facing::Left}, {220, Facing::Up}, {222, Facing::Right},
	{224, Facing::Down}, {226, Facing::Left}, {230, Facing::Up}, {232, Facing::Right}, {234, Facing::Down},
	{236, Facing::Left}, {240, Facing::Up}, {242, Facing::Right}, {244, Facing::Down}, {246, Facing::Left},
	{250, Facing::Up}, {252, Facing::Right}, {254, Facing::Down}, {256, Facing::Left}, {260, Facing::Up},
	{262, Facing::Right}, {264, Facing::Down}, {266, Facing::Left}, {270, Facing::Up}, {272, Facing::Right},
	{287, Facing::Up}
}};
inline constexpr std::uint16_t kRopeSound = 0x603, kRopeSoundFrame = 107;
// Dig's spins (field-movement.md, From the party menu, Dig), as the Escape Rope's: from each frame on, counting the A
// that picks Dig as 1, the player faces the way given, before the warp on kDigFrames and after it, ending facing down
// (tools/harness/field_move_spin.py).
inline constexpr std::array<SpinStep, 51> kDigSpin{{
	{225, Facing::Down}, {235, Facing::Left}, {245, Facing::Up}, {255, Facing::Right}, {265, Facing::Down},
	{271, Facing::Left}, {277, Facing::Up}, {283, Facing::Right}, {289, Facing::Down}, {291, Facing::Left},
	{293, Facing::Up}, {295, Facing::Right}, {297, Facing::Down}, {299, Facing::Left}, {301, Facing::Up},
	{303, Facing::Right}, {307, Facing::Up}, {309, Facing::Right}, {311, Facing::Down}, {313, Facing::Left},
	{317, Facing::Up}, {319, Facing::Right}, {321, Facing::Down}, {323, Facing::Left}, {327, Facing::Up},
	{329, Facing::Right}, {331, Facing::Down}, {333, Facing::Left}, {337, Facing::Up}, {339, Facing::Right},
	{341, Facing::Down}, {343, Facing::Left}, {347, Facing::Up}, {349, Facing::Right}, {351, Facing::Down},
	{353, Facing::Left}, {357, Facing::Up}, {359, Facing::Right}, {361, Facing::Down}, {363, Facing::Left},
	{367, Facing::Up}, {369, Facing::Right}, {371, Facing::Down}, {373, Facing::Left}, {377, Facing::Up},
	{379, Facing::Right}, {381, Facing::Down}, {383, Facing::Left}, {387, Facing::Up}, {389, Facing::Right},
	{404, Facing::Up}
}};
inline constexpr std::array<SpinStep, 36> kDigArrivalSpin{{
	{547, Facing::Right}, {549, Facing::Down}, {551, Facing::Left}, {555, Facing::Up}, {557, Facing::Right},
	{559, Facing::Down}, {561, Facing::Left}, {565, Facing::Up}, {567, Facing::Right}, {569, Facing::Down},
	{571, Facing::Left}, {575, Facing::Up}, {577, Facing::Right}, {579, Facing::Down}, {581, Facing::Left},
	{585, Facing::Up}, {587, Facing::Right}, {589, Facing::Down}, {591, Facing::Left}, {595, Facing::Down},
	{597, Facing::Left}, {599, Facing::Up}, {601, Facing::Right}, {603, Facing::Down}, {605, Facing::Left},
	{607, Facing::Up}, {609, Facing::Right}, {611, Facing::Down}, {617, Facing::Left}, {623, Facing::Up},
	{629, Facing::Right}, {635, Facing::Down}, {645, Facing::Left}, {659, Facing::Up}, {677, Facing::Right},
	{699, Facing::Down}
}};
// Teleport's, as Dig's a frame earlier before the warp and two after it; Fly's one turn up before its warp.
inline constexpr std::array<SpinStep, 51> kTeleportSpin{{
	{224, Facing::Down}, {234, Facing::Left}, {244, Facing::Up}, {254, Facing::Right}, {264, Facing::Down},
	{270, Facing::Left}, {276, Facing::Up}, {282, Facing::Right}, {288, Facing::Down}, {290, Facing::Left},
	{292, Facing::Up}, {294, Facing::Right}, {296, Facing::Down}, {298, Facing::Left}, {300, Facing::Up},
	{302, Facing::Right}, {306, Facing::Up}, {308, Facing::Right}, {310, Facing::Down}, {312, Facing::Left},
	{316, Facing::Up}, {318, Facing::Right}, {320, Facing::Down}, {322, Facing::Left}, {326, Facing::Up},
	{328, Facing::Right}, {330, Facing::Down}, {332, Facing::Left}, {336, Facing::Up}, {338, Facing::Right},
	{340, Facing::Down}, {342, Facing::Left}, {346, Facing::Up}, {348, Facing::Right}, {350, Facing::Down},
	{352, Facing::Left}, {356, Facing::Up}, {358, Facing::Right}, {360, Facing::Down}, {362, Facing::Left},
	{366, Facing::Up}, {368, Facing::Right}, {370, Facing::Down}, {372, Facing::Left}, {376, Facing::Up},
	{378, Facing::Right}, {380, Facing::Down}, {382, Facing::Left}, {386, Facing::Up}, {388, Facing::Right},
	{403, Facing::Up}
}};
inline constexpr std::array<SpinStep, 36> kTeleportArrivalSpin{{
	{545, Facing::Right}, {547, Facing::Down}, {549, Facing::Left}, {553, Facing::Up}, {555, Facing::Right},
	{557, Facing::Down}, {559, Facing::Left}, {563, Facing::Up}, {565, Facing::Right}, {567, Facing::Down},
	{569, Facing::Left}, {573, Facing::Up}, {575, Facing::Right}, {577, Facing::Down}, {579, Facing::Left},
	{583, Facing::Up}, {585, Facing::Right}, {587, Facing::Down}, {589, Facing::Left}, {593, Facing::Down},
	{595, Facing::Left}, {597, Facing::Up}, {599, Facing::Right}, {601, Facing::Down}, {603, Facing::Left},
	{605, Facing::Up}, {607, Facing::Right}, {609, Facing::Down}, {615, Facing::Left}, {621, Facing::Up},
	{627, Facing::Right}, {633, Facing::Down}, {643, Facing::Left}, {657, Facing::Up}, {675, Facing::Right},
	{697, Facing::Down}
}};
inline constexpr std::array<SpinStep, 1> kFlySpin{{{344, Facing::Up}}};

}  // namespace pt::sim
