#pragma once

#include <cstdint>
#include <vector>

#include "formats/g2d.h"
#include "formats/text.h"
#include "fs/tree.h"
#include "render/types.h"
#include "rom/rom.h"

// The title screen's top screen (docs/design/title-screen.md): the bands, the blended gradient over them, the logo
// and the blinking PRESS START.
namespace pt::apps {

// PRESS START: bank 609, entry 0.
inline constexpr std::uint16_t kTitleBank = 609, kPressStart = 0;
// Frames after the title appears: PRESS START first shows at kTitleFirstShown, then kTitleBlink frames on and as many
// off (title-screen.md, Timing).
inline constexpr std::uint32_t kTitleFirstShown = 66, kTitleBlink = 32;

struct TitleArt {
	formats::g2d::Tiles bandTiles, logoTiles;
	formats::g2d::Screen bands, gradient, logo;
	std::vector<std::uint16_t> colors, logoColors;  // the bands' and gradient's 16 rows; the logo's 256
	formats::Font font;
	std::vector<std::uint16_t> pressStart;  // character codes
};

[[nodiscard]] rom::Result<TitleArt> readTitleArt(const fs::Tree &tree);

// Whether PRESS START shows `frame` frames after the title appeared.
[[nodiscard]] bool pressStartShown(std::uint32_t frame);

// The top screen `frame` frames after the title appeared.
[[nodiscard]] render::Picture titlePicture(const TitleArt &art, std::uint32_t frame);

}  // namespace pt::apps
