// Command 299's autograph screen (docs/design/field-menus.md, The autograph screen): strokes against the canvas bytes
// tools/harness/menu_autograph.py read from the save after YES, and the stages DONE, YES and NO lead to.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "apps/autograph_screen.h"
#include "rom_fixture.h"

namespace {

using namespace pt;
using apps::AutographStage;
using apps::TouchPoint;

// The harness's touches land a pixel right of and below where it touches (menu_autograph.py, with the brush's offset):
// the points here are where the game took them.
constexpr std::int32_t kLanded = 1;

apps::AutographScreen opened() {
	apps::AutographScreen s;
	for (std::uint32_t f = 0; f < apps::kAutographOpenFrames; ++f)
		apps::stepAutograph(s, std::nullopt);
	PT_CHECK(s.stage == AutographStage::Drawing);
	return s;
}

void touchFor(apps::AutographScreen &s, TouchPoint p, std::uint32_t frames) {
	for (std::uint32_t f = 0; f < frames; ++f)
		apps::stepAutograph(s, p);
	apps::stepAutograph(s, std::nullopt);
}

void strokes() {
	// "dot-yes": a touch held 2 frames at (100, 100) sets the 2 x 2 square at the canvas's (70, 30).
	apps::AutographScreen dot = opened();
	touchFor(dot, {100 + kLanded, 100 + kLanded}, 2);  // the game took (69, 29), inked a pixel on
	PT_CHECK(dot.canvas[0x286] == 0xC0 && dot.canvas[0x287] == 0xC0);
	PT_CHECK(std::ranges::count_if(dot.canvas, [](std::uint8_t b) { return b != 0; }) == 2);
	PT_CHECK(dot.sounds.empty() && !dot.penWay);  // no move, no pen sound
	// A single frame draws nothing.
	apps::AutographScreen tap = opened();
	touchFor(tap, {100, 100}, 1);
	PT_CHECK(std::ranges::all_of(tap.canvas, [](std::uint8_t b) { return b == 0; }));
	// "done-yes": the stroke from (40, 80) by (4, 2) a frame, its first bytes as the save kept them.
	apps::AutographScreen line = opened();
	int heard = 0;  // once: the stroke never turns back
	for (std::int32_t i = 0; i < 30; ++i) {
		apps::stepAutograph(line, TouchPoint{40 + 4 * i + kLanded, 80 + 2 * i + kLanded});
		heard += line.sounds == std::vector<std::uint16_t>{apps::kAutographPenSound} ? 1 : 0;
	}
	PT_CHECK(heard == 1);
	const std::vector<std::pair<std::size_t, std::uint8_t>> first{
		{0xCA, 0x1C}, {0xCB, 0x7C}, {0xCC, 0xF0}, {0xCD, 0xC0}, {0xD4, 0x01}, {0xD5, 0x07}, {0xD6, 0x1F}, {0xD7, 0x7C},
		{0x190, 0xF0}, {0x191, 0xC0}, {0x198, 0x01}};
	for (const auto &[at, byte] : first)
		PT_CHECK(line.canvas[at] == byte);
	for (std::size_t at = 0; at < 0xCA; ++at)
		PT_CHECK(line.canvas[at] == 0);
	PT_CHECK(apps::canvasInk(line.canvas, 10, 10) && !apps::canvasInk(line.canvas, 9, 10));
	// A move of 2 pixels is not heard, one of 3 is; turning back is heard again.
	apps::AutographScreen turns = opened();
	const auto heardAt = [&](std::int32_t x) {
		apps::stepAutograph(turns, TouchPoint{x, 100});
		return turns.sounds == std::vector<std::uint16_t>{apps::kAutographPenSound};
	};
	PT_CHECK(!heardAt(100) && !heardAt(102) && heardAt(105) && !heardAt(110) && heardAt(106));
}

void stages() {
	apps::AutographScreen s = opened();
	touchFor(s, {102, 102}, 3);
	const apps::AutographCanvas drawn = s.canvas;
	// DONE asks; a touch on YES before the buttons show does nothing.
	touchFor(s, {230, 180}, 6);
	PT_CHECK(s.stage == AutographStage::Asking);
	touchFor(s, {224, 64}, 6);
	PT_CHECK(!s.button);
	while (s.frames < apps::kAutographAskFrames)
		apps::stepAutograph(s, std::nullopt);
	// NO asks whether to redo; NO there goes back with the drawing kept.
	touchFor(s, {224, 100}, 6);
	PT_CHECK(s.button == 1);
	for (std::uint32_t f = 0; f < apps::kAutographPressFrames; ++f)
		apps::stepAutograph(s, std::nullopt);
	PT_CHECK(s.stage == AutographStage::Redo);
	auto answer = [&](TouchPoint p) {
		while (s.frames < apps::kAutographAskFrames)
			apps::stepAutograph(s, std::nullopt);
		touchFor(s, p, 6);
		for (std::uint32_t f = 0; f < apps::kAutographPressFrames; ++f)
			apps::stepAutograph(s, std::nullopt);
	};
	answer({224, 100});
	PT_CHECK(s.stage == AutographStage::Drawing && s.canvas == drawn);
	// Asked again: NO, then YES to redo clears it.
	touchFor(s, {230, 180}, 6);
	answer({224, 100});
	answer({224, 64});
	const auto blank = [](std::uint8_t b) { return b == 0; };
	PT_CHECK(s.stage == AutographStage::Drawing && std::ranges::all_of(s.canvas, blank));
	// Drawn, DONE and YES: the fade out, then closed with the drawing.
	touchFor(s, {102, 102}, 3);
	touchFor(s, {230, 180}, 6);
	answer({224, 64});
	PT_CHECK(s.stage == AutographStage::Closing && s.canvas == drawn);
	for (std::uint32_t f = 0; f < apps::kAutographCloseFrames; ++f)
		apps::stepAutograph(s, std::nullopt);
	PT_CHECK(s.stage == AutographStage::Closed);
}

// menu_autograph.py's cases that end, as strokes of touches a frame apart; with PT_AUTOGRAPH_CANVAS, the canvases
// written there as CASE.canvas.bin for the harness to compare with the save's.
void harnessCases() {
	using Stroke = std::vector<TouchPoint>;
	const auto stroke = [](std::int32_t x, std::int32_t y, std::int32_t dx, std::int32_t dy, std::int32_t n) {
		Stroke out;
		for (std::int32_t i = 0; i < n; ++i)
			out.push_back({x + dx * i + kLanded, y + dy * i + kLanded});
		return out;
	};
	const std::vector<std::pair<const char *, std::vector<Stroke>>> cases{
		{"done-yes", {stroke(40, 80, 4, 2, 30)}},
		{"dot-yes", {stroke(100, 100, 0, 0, 2)}},
		{"slopes-yes",
		 {stroke(40, 76, 3, 1, 15), stroke(40, 95, 2, 3, 12), stroke(200, 80, -5, 2, 20), stroke(60, 130, 7, -3, 12)}},
	};
	const char *folder = std::getenv("PT_AUTOGRAPH_CANVAS");
	for (const auto &[name, strokes] : cases) {
		apps::AutographScreen s = opened();
		for (const Stroke &k : strokes) {
			for (const TouchPoint p : k)
				apps::stepAutograph(s, p);
			apps::stepAutograph(s, std::nullopt);
		}
		if (folder == nullptr)
			continue;
		if (std::FILE *f = std::fopen((std::string(folder) + "/" + name + ".canvas.bin").c_str(), "wb")) {
			std::fwrite(s.canvas.data(), 1, s.canvas.size(), f);
			std::fclose(f);
		}
	}
}

// The PC's pen: the pad moves it 2 pixels a frame, Confirm held draws, Menu is DONE.
void pen() {
	apps::AutographScreen s = opened();
	input::Actions right, confirm, both, menu;
	right.set(static_cast<std::size_t>(input::Action::Right));
	confirm.set(static_cast<std::size_t>(input::Action::Confirm));
	both = right | confirm;
	menu.set(static_cast<std::size_t>(input::Action::Menu));
	const TouchPoint start = s.pen;
	apps::stepAutographPen(s, {}, right);
	PT_CHECK(s.pen.x == start.x + 2 && s.pen.y == start.y);
	for (int f = 0; f < 4; ++f)
		apps::stepAutographPen(s, {}, both);
	PT_CHECK(apps::canvasInk(s.canvas, s.pen.x - apps::kCanvasX + 1, s.pen.y - apps::kCanvasY + 1));  // a pixel on
	apps::stepAutographPen(s, menu, {});
	PT_CHECK(s.stage == AutographStage::Asking);
}

}  // namespace

int main() {
	strokes();
	stages();
	pen();
	harnessCases();
	return test::finish("autograph_screen_test");
}
