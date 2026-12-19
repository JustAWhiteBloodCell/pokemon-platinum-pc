#pragma once

// What poketch_*.cpp share and nothing else uses: the panel's layout and colours, the drawing helpers, and each app's
// face and buttons (docs/design/poketch.md, The panel).

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "apps/poketch_screen.h"

namespace pt::apps::poketch_parts {

constexpr std::uint16_t rgb15(int r, int g, int b) { return static_cast<std::uint16_t>(r | g << 5 | b << 10); }
// The engine's own look (controls.md, The PC interface): a dark case, a pale face, dark marks.
constexpr std::uint16_t kCase = rgb15(6, 7, 10), kEdge = rgb15(11, 12, 15), kFocusEdge = rgb15(31, 17, 2),
						kFace = rgb15(22, 26, 20), kMark = rgb15(4, 6, 4), kKey = rgb15(16, 20, 15),
						kInk = rgb15(31, 31, 31), kShadow = rgb15(10, 10, 12), kDim = rgb15(19, 20, 23),
						kShadeLight = rgb15(15, 18, 14), kShadeDark = rgb15(9, 11, 8), kHpHigh = rgb15(4, 22, 8), kHpMid = rgb15(28, 22, 2), kHpLow = rgb15(28, 6, 4);
constexpr int kBorder = 2, kTitleTop = 2, kFaceLeft = 6, kFaceTop = 20;
constexpr int kFaceWidth = static_cast<int>(kPoketchWidth) - 2 * kFaceLeft;
constexpr int kFaceHeight = static_cast<int>(kPoketchHeight) - kFaceTop - kFaceLeft;

// A list's rows on the face: the first's top and each one's height.
constexpr int kRowTop = 22, kRowHeight = 15;

// A seven-segment digit's size, and the gap between two.
constexpr int kDigitWidth = 14, kDigitHeight = 26, kStroke = 3, kDigitGap = 4;

void fill(render::Picture &out, int x0, int y0, int w, int h, std::uint16_t c);
// A seven-segment digit, kDigitWidth by kDigitHeight scaled by `scale` / 2, its top left at (x, y).
void digit(render::Picture &out, int x, int y, std::uint8_t value, int scale = 2);
// Plain words as character codes.
[[nodiscard]] std::vector<std::uint16_t> plain(std::string_view words);
// The letters that fit in `width` pixels, from the first.
[[nodiscard]] std::vector<std::uint16_t> clipped(const formats::Font &font, std::vector<std::uint16_t> codes, int width);

// A grid of buttons on an app's face: `columns` across and `rows` down, each `width` by `height` with `gap` between,
// the first's top left at (left, top), in panel pixels.
struct Buttons {
	int columns = 0, rows = 0, left = 0, top = 0, width = 0, height = 0, gap = 0;
	[[nodiscard]] int count() const { return columns * rows; }
	[[nodiscard]] int x(int k) const { return left + (k % columns) * (width + gap); }
	[[nodiscard]] int y(int k) const { return top + (k / columns) * (height + gap); }
	// The button at panel pixel (px, py), if any.
	[[nodiscard]] std::optional<int> at(int px, int py) const;
};

// An app as the panel works it: its face, its buttons, what a press of button k does, and its step: the presses
// (none without focus) and where the mouse is in panel pixels.
struct Mouse {
	std::optional<std::array<int, 2>> at;  // none: not over the picture
	bool moved = false, clicked = false, held = false;
};
using Face = void (*)(render::Picture &, const formats::Font &, const PoketchScreen &, const script::watch::Watch &,
					  const PoketchText &);
using Press = PoketchAsk (*)(PoketchScreen &, int button);
struct AppPanel;
using Step = PoketchAsk (*)(PoketchScreen &, const AppPanel &, const input::Actions &, const Mouse &);
struct AppPanel {
	Face face = nullptr;  // none: not built yet
	Buttons buttons{};
	Press press = nullptr;
	Step step = nullptr;  // none: nothing to work
};
// The step of an app worked by its buttons alone: the mouse points and clicks; the directions and Confirm.
PoketchAsk stepButtons(PoketchScreen &screen, const AppPanel &app, const input::Actions &pressed, const Mouse &mouse);
// The focus cursor moved by the directions over `b`, kept on its buttons.
void steer(std::uint8_t &cursor, const Buttons &b, const input::Actions &pressed);
// The apps in poketch_tools.cpp, for appPanel's table.
[[nodiscard]] AppPanel kitchenTimerPanel();
[[nodiscard]] AppPanel dotArtistPanel();
[[nodiscard]] AppPanel moveTesterPanel();
[[nodiscard]] AppPanel trainerCounterPanel();
[[nodiscard]] AppPanel matchupCheckerPanel();
[[nodiscard]] AppPanel dowsingPanel();
[[nodiscard]] AppPanel berrySearcherPanel();
[[nodiscard]] AppPanel colorChangerPanel();
[[nodiscard]] AppPanel markingMapPanel();
// One step of the kitchen timer's count, while it is the app shown.
void countDown(KitchenTimer &timer);

// By app number (poketch_faces.cpp).
[[nodiscard]] const AppPanel &appPanel(script::watch::App app);

}  // namespace pt::apps::poketch_parts
