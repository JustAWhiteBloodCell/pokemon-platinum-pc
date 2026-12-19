#include "apps/poketch_screen.h"

#include <string_view>

#include "apps/menu_draw.h"
#include "apps/naming_screen.h"

namespace pt::apps {

using input::Action;

PoketchAsk stepPoketch(PoketchScreen &screen, const input::Actions &pressed, const sim::watch::Watch &watch) {
	if (!watch.given) {
		screen = {};
		return {};
	}
	if (input::has(pressed, Action::Watch)) {
		if (!screen.shown) {
			screen.shown = true;
		} else if (!screen.focused) {
			screen.focused = true;
		} else {
			screen = {};
		}
		return {};
	}
	if (screen.focused && input::has(pressed, Action::Cancel)) {
		screen.focused = false;
		return {};
	}
	if (screen.shown && (input::has(pressed, Action::WatchNext) || input::has(pressed, Action::WatchBack))) {
		return {.page = true, .next = input::has(pressed, Action::WatchNext)};
	}
	return {};
}

namespace {

constexpr std::uint16_t rgb15(int r, int g, int b) { return static_cast<std::uint16_t>(r | g << 5 | b << 10); }
// The engine's own look (controls.md, The PC interface): a dark case, a pale face, dark segments.
constexpr std::uint16_t kCase = rgb15(6, 7, 10), kEdge = rgb15(11, 12, 15), kFocusEdge = rgb15(31, 17, 2),
						kFace = rgb15(22, 26, 20), kSegment = rgb15(4, 6, 4), kInk = rgb15(31, 31, 31),
						kShadow = rgb15(10, 10, 12), kDim = rgb15(19, 20, 23);
constexpr int kBorder = 2, kTitleTop = 2, kFaceLeft = 6, kFaceTop = 20;
constexpr int kFaceWidth = static_cast<int>(kPoketchWidth) - 2 * kFaceLeft;
constexpr int kFaceHeight = static_cast<int>(kPoketchHeight) - kFaceTop - kFaceLeft;

void fill(render::Picture &out, int x0, int y0, int w, int h, std::uint16_t c) {
	for (int y = y0; y < y0 + h; ++y) {
		for (int x = x0; x < x0 + w; ++x) {
			putPixel15(out, x, y, c);
		}
	}
}

// A seven-segment digit, kDigitWidth by kDigitHeight, its top left at (x, y). Segments a-g as usual: top, upper
// right, lower right, bottom, lower left, upper left, middle.
constexpr int kDigitWidth = 14, kDigitHeight = 26, kStroke = 3, kDigitGap = 4;
constexpr std::array<std::uint8_t, 10> kSegments{0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};

void digit(render::Picture &out, int x, int y, std::uint8_t value) {
	const std::uint8_t on = kSegments[value % kSegments.size()];
	const int half = kDigitHeight / 2;
	const auto lit = [&](int bit) { return (on >> bit & 1) != 0; };
	if (lit(0)) fill(out, x, y, kDigitWidth, kStroke, kSegment);
	if (lit(1)) fill(out, x + kDigitWidth - kStroke, y, kStroke, half, kSegment);
	if (lit(2)) fill(out, x + kDigitWidth - kStroke, y + half, kStroke, half, kSegment);
	if (lit(3)) fill(out, x, y + kDigitHeight - kStroke, kDigitWidth, kStroke, kSegment);
	if (lit(4)) fill(out, x, y + half, kStroke, half, kSegment);
	if (lit(5)) fill(out, x, y, kStroke, half, kSegment);
	if (lit(6)) fill(out, x, y + half - kStroke / 2, kDigitWidth, kStroke, kSegment);
}

std::vector<std::uint16_t> plain(std::string_view words) {
	std::vector<std::uint16_t> out;
	for (const char c : words) {
		if (const auto code = typedCode(static_cast<unsigned char>(c))) {
			out.push_back(*code);
		}
	}
	return out;
}

// The digital watch (app 0): the hour and minute, HH:MM, in the middle of the face.
void digitalWatch(render::Picture &out, const formats::Font &, const sim::watch::Watch &, const PoketchText &text) {
	constexpr int kColon = 6;
	const int width = 4 * kDigitWidth + 3 * kDigitGap + kColon;
	int x = kFaceLeft + (kFaceWidth - width) / 2;
	const int y = kFaceTop + (kFaceHeight - kDigitHeight) / 2;
	const std::array<std::uint8_t, 4> digits{static_cast<std::uint8_t>(text.now.hour / 10),
											 static_cast<std::uint8_t>(text.now.hour % 10),
											 static_cast<std::uint8_t>(text.now.minute / 10),
											 static_cast<std::uint8_t>(text.now.minute % 10)};
	for (std::size_t k = 0; k < digits.size(); ++k) {
		digit(out, x, y, digits[k]);
		x += kDigitWidth + kDigitGap;
		if (k == 1) {
			fill(out, x, y + kDigitHeight / 3 - 1, kStroke, kStroke, kSegment);
			fill(out, x, y + 2 * kDigitHeight / 3 - 1, kStroke, kStroke, kSegment);
			x += kColon;
		}
	}
}

// Each app's face, by app number; none: not built yet (poketch.md, Order of work).
using Face = void (*)(render::Picture &, const formats::Font &, const sim::watch::Watch &, const PoketchText &);
constexpr std::array<Face, sim::watch::kApps> kFaces{digitalWatch};

}  // namespace

render::Picture poketchPicture(const formats::Font &font, const PoketchScreen &screen, const sim::watch::Watch &watch,
							   const PoketchText &text) {
	render::Picture out{{kPoketchWidth, kPoketchHeight},
						std::vector<std::uint8_t>(std::size_t{kPoketchWidth} * kPoketchHeight * render::kRgbaBytes)};
	const int w = static_cast<int>(kPoketchWidth), h = static_cast<int>(kPoketchHeight);
	fill(out, 0, 0, w, h, screen.focused ? kFocusEdge : kEdge);
	fill(out, kBorder, kBorder, w - 2 * kBorder, h - 2 * kBorder, kCase);
	const auto app = static_cast<std::size_t>(watch.shown);
	if (app < text.appNames.size()) {
		writeLetters(out, font, text.appNames[app], kFaceLeft, kTitleTop, kInk, kShadow);
	}
	fill(out, kFaceLeft, kFaceTop, kFaceWidth, kFaceHeight, kFace);
	if (app < kFaces.size() && kFaces[app] != nullptr) {
		kFaces[app](out, font, watch, text);
	} else {
		writeLetters(out, font, plain("NOT THERE YET"), kFaceLeft + 4, kFaceTop + 4, kDim, kShadow);
	}
	return out;
}

}  // namespace pt::apps
