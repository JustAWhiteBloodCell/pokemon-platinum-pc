#pragma once

// Command 299's autograph screen's state and input (docs/design/field-menus.md, The autograph screen): an autograph
// drawn on a canvas by touch, DONE, then whether it is right and whether to redo it. The game takes touches only;
// on the PC a pen moved by the pad touches where it is while Confirm is held (stepAutographPen).

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "input/controls.h"

namespace pt::apps {

// The canvas: 192 x 64 pixels at the bottom screen's (32, 72), kept as the save keeps it (block 0 + 0x5BA8): one bit
// a pixel in 8 x 8 tiles, 24 tiles a row, a byte a tile's row with its leftmost pixel in the low bit
// (menu_autograph.py, `confirmed`).
inline constexpr std::int32_t kCanvasWidth = 192, kCanvasHeight = 64, kCanvasX = 32, kCanvasY = 72;
inline constexpr std::size_t kCanvasBytes = 0x600;
using AutographCanvas = std::array<std::uint8_t, kCanvasBytes>;
[[nodiscard]] bool canvasInk(const AutographCanvas &canvas, std::int32_t x, std::int32_t y);

// A point on the bottom screen.
struct TouchPoint {
	std::int32_t x = 0, y = 0;
	bool operator==(const TouchPoint &) const = default;
};

// The sounds the screen starts (menu_autograph.py): as it opens, the pen's first move, DONE and a question's button.
inline constexpr std::uint16_t kAutographOpenSound = 0x5DC, kAutographPenSound = 0x69A, kAutographDoneSound = 0x5DD,
							   kAutographButtonSound = 0x5E4;

// Frames, counted as menu_autograph.py's probe saw them: the fade in ends and touches count; from DONE to the
// question's buttons; from a button's touch to its answer taking effect; the fade out.
inline constexpr std::uint32_t kAutographOpenFrames = 45, kAutographAskFrames = 49, kAutographPressFrames = 17,
							   kAutographCloseFrames = 32;

// Drawing; whether the autograph is right (bank 425 entry 10); whether to redo it (entry 11); the fade out after YES.
enum class AutographStage : std::uint8_t { Opening, Drawing, Asking, Redo, Closing, Closed };

struct AutographScreen {
	AutographCanvas canvas{};
	AutographStage stage = AutographStage::Opening;
	std::uint32_t frames = 0;              // in the stage
	std::optional<TouchPoint> last;        // the pen's point on the frame before, while touching
	std::optional<std::uint8_t> button;    // the question's button pressed (0 YES, 1 NO), its answer pending
	std::uint32_t pressedFrames = 0;       // since that press
	std::optional<TouchPoint> penWay;      // the pen's last counted move's way on each axis, -1 or 1
	TouchPoint pen{kCanvasX + kCanvasWidth / 2, kCanvasY + kCanvasHeight / 2};  // the PC's pen
	std::vector<std::uint16_t> sounds;     // started on this frame
	bool operator==(const AutographScreen &) const = default;
};

// One DS frame with the screen touched at `touch` or not.
void stepAutograph(AutographScreen &screen, std::optional<TouchPoint> touch);
// One frame on the PC: the pad moves the pen, Confirm held touches where it is, Menu touches DONE.
void stepAutographPen(AutographScreen &screen, const input::Actions &pressed, const input::Actions &held);

}  // namespace pt::apps
