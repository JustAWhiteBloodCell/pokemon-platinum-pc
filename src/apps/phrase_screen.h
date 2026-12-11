#pragma once

// Command 782's phrase screen (docs/design/field-menus.md, The phrase screen): a phrase of two words to edit, with
// CONFIRM and CANCEL and the words' groups on the top screen, and the list's modes on the bottom one.

#include <cstdint>
#include <vector>

#include "apps/menu_draw.h"
#include "formats/g2d.h"
#include "fs/tree.h"
#include "render/types.h"
#include "rom/rom.h"

namespace pt::apps {

// graphic/pmsi.narc's layers: on the top screen the frame (BG0), the list (BG1, 512 x 256) and the backdrop (BG3) in
// one palette; on the bottom screen one layer and its own palette.
struct PhraseArt {
	formats::g2d::Screen frame, list, backdrop, modes;
	formats::g2d::Tiles frameTiles, listTiles, backdropTiles, modeTiles;
	std::vector<std::uint16_t> colors, modeColors;
};
[[nodiscard]] rom::Result<PhraseArt> readPhraseArt(const fs::Tree &tree);

// The top and bottom screens as the screen opens, the list at its top.
[[nodiscard]] render::Picture phraseTop(const PhraseArt &art);
[[nodiscard]] render::Picture phraseBottom(const PhraseArt &art);

}  // namespace pt::apps
