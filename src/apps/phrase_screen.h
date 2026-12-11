#pragma once

// Command 782's phrase screen (docs/design/field-menus.md, The phrase screen): a phrase of two words to edit, with
// CONFIRM and CANCEL and the words' groups on the top screen, and the list's modes on the bottom one.

#include <array>
#include <cstdint>
#include <vector>

#include "apps/menu_draw.h"
#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "render/types.h"
#include "rom/rom.h"

namespace pt::apps {

// The word groups as bank 436 names them, in the grid's order, left to right and down.
inline constexpr std::size_t kPhraseGroups = 12;

// graphic/pmsi.narc's layers: on the top screen the frame (BG0), the list (BG1, 512 x 256) and the backdrop (BG3) in
// one palette; on the bottom screen one layer, the mode buttons copied into it, and its own palette. The text: the
// groups' names (bank 436), CONFIRM and CANCEL (438) and the screen's lines (437).
struct PhraseArt {
	formats::g2d::Screen frame, list, backdrop, modes;
	formats::g2d::Tiles frameTiles, listTiles, backdropTiles, modeTiles;
	std::array<formats::g2d::Screen, 2> buttons;  // GROUP MODE chosen, ABC MODE not
	std::vector<std::uint16_t> colors, modeColors;
	formats::Font font;
	std::vector<formats::Message> groups, plates, lines;
};
[[nodiscard]] rom::Result<PhraseArt> readPhraseArt(const fs::Tree &tree);

// What the screen shows as it opens: which groups the player may pick from (the rest show as ???).
struct PhraseView {
	std::array<bool, kPhraseGroups> groups{};
};

// The top and bottom screens as the screen opens, the list at its top and the phrase's word chosen.
[[nodiscard]] render::Picture phraseTop(const PhraseArt &art, const PhraseView &view);
[[nodiscard]] render::Picture phraseBottom(const PhraseArt &art);

}  // namespace pt::apps
