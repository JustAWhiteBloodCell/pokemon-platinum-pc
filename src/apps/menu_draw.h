#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "formats/g2d.h"
#include "formats/text.h"
#include "render/types.h"

// Drawing a menu screen's pieces into a 256 x 192 picture: colours, letters, sprites' cells and background layers.
namespace pt::apps {

inline constexpr std::uint32_t kTileSize = 8;      // a background tile's side, in pixels
inline constexpr std::size_t kRowColors = 16;      // a palette row
inline constexpr std::uint32_t kScreenWidth = 256, kScreenHeight = 192;  // one DS screen
// The DS's blending and brightness count in sixteenths: 16 is all of a layer, or full brightness.
inline constexpr unsigned kBlendFull = 16;
inline constexpr const char *kFontArchive = "graphic/pl_font.narc", *kBankArchive = "msgdata/pl_msg.narc";
inline constexpr std::uint16_t kMessageFont = 0;  // kFontArchive's member for messages

// A 15-bit colour holds three 5-bit channels, red lowest.
inline constexpr unsigned kChannelBits = 5;
inline constexpr std::uint16_t kChannelMask = (1u << kChannelBits) - 1;
// A 5-bit channel widened to 8 bits, its top bits repeated below.
[[nodiscard]] constexpr std::uint8_t widen5(unsigned v) {
	return static_cast<std::uint8_t>(v << (8 - kChannelBits) | v >> (2 * kChannelBits - 8));
}

// An 8-bit channel narrowed to the DS's 5 bits.
[[nodiscard]] constexpr unsigned narrow8(std::uint8_t v) { return v >> (8 - kChannelBits); }

// A screen-sized picture, opaque black.
[[nodiscard]] render::Picture blackScreen();

// A 15-bit colour as opaque RGBA, each 5 bits widened to 8.
[[nodiscard]] std::array<std::uint8_t, 4> rgbaOf15(std::uint16_t color);

// A message's character codes, without its commands.
[[nodiscard]] std::vector<std::uint16_t> characters(const formats::Message &message);
// The same with its buffer commands (group 0x01) filled from `buffers`; one past them draws nothing.
[[nodiscard]] std::vector<std::uint16_t> characters(const formats::Message &message,
													 std::span<const std::vector<std::uint16_t>> buffers);

// The digit 0's character code; 1 to 9 follow it (text.md, Characters).
inline constexpr std::uint16_t kDigitZero = 0x121;

// `n`'s decimal digits as character codes, zero-padded on the left to `width`.
[[nodiscard]] std::vector<std::uint16_t> numberCodes(std::uint32_t n, std::size_t width = 0);

// One pixel in a 15-bit colour; nothing outside the picture.
void putPixel15(render::Picture &out, std::int64_t x, std::int64_t y, std::uint16_t color);

// The opaque pixels of `rgba`, `width` x `height`, with their top left at (x0, y0); nothing outside `out`.
void pasteOpaque(render::Picture &out, std::span<const std::uint8_t> rgba, std::uint32_t width, std::uint32_t height,
				 std::int64_t x0, std::int64_t y0);
void pasteOpaque(render::Picture &out, const render::Picture &in, std::int64_t x0, std::int64_t y0);

// The font's letters from (x, y), its colour 1 in `ink` and 2 in `shadow`. Returns the x after the last letter.
std::int64_t writeLetters(render::Picture &out, const formats::Font &font, std::span<const std::uint16_t> codes,
						  std::int64_t x, std::int64_t y, std::uint16_t ink, std::uint16_t shadow);
// The width of the letters in the font.
[[nodiscard]] std::int64_t lettersWidth(const formats::Font &font, std::span<const std::uint16_t> codes);

// A cell's opaque pixels with its centre at (cx, cy), in `colors` (each OAM entry's colour row as stored). A cell whose
// tiles are short leaves its pixels as they were.
void drawCellAt(render::Picture &out, const formats::g2d::Cells &cells, std::size_t cell, const formats::g2d::Tiles &tiles,
				const formats::g2d::Palettes &colors, std::int32_t cx, std::int32_t cy);

// The cell a sequence shows `frames` after it started: looping in modes 2 and 4, else held on its last frame. The
// sequence has at least one frame.
[[nodiscard]] std::size_t cellAfter(const formats::g2d::Sequence &sequence, std::uint32_t frames);

// Every pixel `level` sixteenths of the way to black, each 5-bit channel as the DS's master brightness does.
void darken(render::Picture &out, std::uint32_t level);

// A text screen's tiles over the picture, each in its entry's colour row of `colors`, colour 0 clear. Tiles that the
// set does not hold are clear. `scrollX` pixels of the screen are left of the picture (whole tiles).
void drawLayer(render::Picture &out, const formats::g2d::Screen &screen, const formats::g2d::Tiles &tiles,
			   std::span<const std::uint16_t> colors, unsigned scrollX = 0);

}  // namespace pt::apps
