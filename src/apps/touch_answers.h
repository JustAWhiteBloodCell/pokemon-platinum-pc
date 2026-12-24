#pragma once

// The common touch YES/NO box's buttons (docs/design/field-menus.md, The autograph screen), from
// graphic/touch_subwindow.narc of the player's ROM.

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "formats/g2d.h"
#include "fs/tree.h"
#include "render/types.h"
#include "rom/rom.h"

namespace pt::apps {

struct TouchAnswers {
	formats::g2d::Tiles tiles;          // member 1
	std::vector<std::uint16_t> colors;  // member 0's two rows: YES's, then NO's
	// Each button's four frames, from at rest to pressed: members 2, 4, 6, 8 for YES and 3, 5, 7, 9 for NO.
	std::array<std::array<formats::g2d::Screen, 4>, 2> frames;
};
[[nodiscard]] rom::Result<TouchAnswers> readTouchAnswers(const fs::Tree &tree);

// Button `answer` (0 YES, 1 NO) in its frame `frame`, both in range, with its top left at (x, y).
void drawTouchAnswer(render::Picture &out, const TouchAnswers &art, std::size_t answer, std::size_t frame,
					 std::int64_t x, std::int64_t y);

}  // namespace pt::apps
