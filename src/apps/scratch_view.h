#pragma once

// The scratch-card screen's art and pictures (docs/design/field-menus.md, The scratch cards), from
// resource/eng/scratch/scratch.narc, overlay 111 and bank 540 of the player's ROM.

#include <array>
#include <cstdint>
#include <vector>

#include "apps/menu_draw.h"
#include "apps/menu_window.h"
#include "apps/play_message.h"
#include "apps/scratch_screen.h"
#include "apps/touch_answers.h"
#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "render/types.h"
#include "rom/rom.h"

namespace pt::apps {

// A background layer: its map, tiles and colours.
struct ScratchLayer {
	formats::g2d::Tiles tiles;
	formats::g2d::Screen map;
};
// A sprite set: each cell drawn once, from the sprite's place to its right and below, and the sequences.
struct ScratchSprites {
	std::vector<render::Picture> cells;
	formats::g2d::Animations animations;
};

inline constexpr std::size_t kGlowColors = 8, kGrowPasses = 8;
struct ScratchArt {
	ScratchLayer film, card, prizes, backdrop;
	std::vector<std::uint16_t> lowerColors, upperColors;
	ScratchSprites symbols, strip, buttons, win;
	std::array<render::Picture, kGlowColors> glow;  // the marker of a card nearly won, in its colours in turn
	// The picked card's steps as it grows, by the place it was picked from, and its steps up.
	std::array<std::array<std::int8_t, kGrowPasses>, kStripCards> growX{};
	std::array<std::int8_t, kGrowPasses> growY{};
	std::array<formats::Font, 3> fonts;   // pl_font's members 0-2
	std::vector<formats::Message> lines;  // bank 540
	std::vector<formats::Message> items;  // bank 392, the items' names
	TouchAnswers answers;
};
[[nodiscard]] rom::Result<ScratchArt> readScratchArt(const rom::Image &image, const fs::Tree &tree);

struct ScratchLook {
	const ScratchArt *art = nullptr;
	const MessageArt *text = nullptr;
	const MenuArt *menu = nullptr;
};
// The two screens as the game shows them, the upper one first.
[[nodiscard]] std::array<render::Picture, 2> scratchScreens(const ScratchLook &look, const ScratchScreen &screen);

// The PC's one screen: both, the upper over the lower, in the middle of a picture twice as wide and high as a DS
// screen, with the pad's place marked while the pad is used.
inline constexpr render::Extent kScratchPicture{2 * kScreenWidth, 2 * kScreenHeight};
[[nodiscard]] render::Picture scratchPicture(const ScratchLook &look, const ScratchScreen &screen);
// The place on the lower screen under a point of that picture, across and down it from 0 to 1; none off it.
[[nodiscard]] std::optional<ScratchPoint> scratchPointAt(std::array<float, 2> at);

}  // namespace pt::apps
