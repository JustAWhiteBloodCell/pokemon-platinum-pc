#include "apps/poketch_screen.h"

#include "apps/menu_draw.h"
#include "apps/poketch_parts.h"

namespace pt::apps {

using input::Action;
using namespace poketch_parts;

namespace {

// The panel's left edge on the DS screen's picture.
constexpr int kPanelLeft = static_cast<int>(kScreenWidth - kPoketchWidth);

// The focus cursor moved by the directions over `b`, kept on its buttons.
void steer(std::uint8_t &cursor, const Buttons &b, const input::Actions &pressed) {
	int k = cursor;
	if (input::has(pressed, Action::Left) && k % b.columns > 0) {
		--k;
	}
	if (input::has(pressed, Action::Right) && k % b.columns + 1 < b.columns) {
		++k;
	}
	if (input::has(pressed, Action::Up) && k >= b.columns) {
		k -= b.columns;
	}
	if (input::has(pressed, Action::Down) && k + b.columns < b.count()) {
		k += b.columns;
	}
	cursor = static_cast<std::uint8_t>(k);
}

}  // namespace

PoketchAsk stepPoketch(PoketchScreen &screen, const input::Actions &pressed, const sim::watch::Watch &watch,
					   const input::Pointer &pointer) {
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
			screen.shown = screen.focused = false;
		}
		return {};
	}
	if (!screen.shown) {
		return {};
	}
	if (input::has(pressed, Action::WatchNext) || input::has(pressed, Action::WatchBack)) {
		screen.button = 0;
		return {.page = true, .next = input::has(pressed, Action::WatchNext)};
	}
	const AppPanel &app = appPanel(watch.shown);
	if (app.press != nullptr && pointer.at) {
		const int x = static_cast<int>((*pointer.at)[0] * kScreenWidth) - kPanelLeft;
		const int y = static_cast<int>((*pointer.at)[1] * kScreenHeight) - static_cast<int>(kPoketchTop);
		if (const auto button = app.buttons.at(x, y)) {
			if (pointer.moved || pointer.clicked) {
				screen.button = static_cast<std::uint8_t>(*button);
			}
			if (pointer.clicked) {
				return app.press(screen, *button);
			}
		}
	}
	if (!screen.focused) {
		return {};
	}
	if (input::has(pressed, Action::Cancel)) {
		screen.focused = false;
		return {};
	}
	if (app.press == nullptr) {
		return {};
	}
	steer(screen.button, app.buttons, pressed);
	if (input::has(pressed, Action::Confirm)) {
		return app.press(screen, screen.button);
	}
	return {};
}

render::Picture poketchPicture(const formats::Font &font, const PoketchScreen &screen, const sim::watch::Watch &watch,
							   const PoketchText &text) {
	render::Picture out{{kPoketchWidth, kPoketchHeight},
						std::vector<std::uint8_t>(std::size_t{kPoketchWidth} * kPoketchHeight * render::kRgbaBytes)};
	const int w = static_cast<int>(kPoketchWidth), h = static_cast<int>(kPoketchHeight);
	fill(out, 0, 0, w, h, screen.focused ? kFocusEdge : kEdge);
	fill(out, kBorder, kBorder, w - 2 * kBorder, h - 2 * kBorder, kCase);
	const auto number = static_cast<std::size_t>(watch.shown);
	if (number < text.appNames.size()) {
		writeLetters(out, font, text.appNames[number], kFaceLeft, kTitleTop, kInk, kShadow);
	}
	fill(out, kFaceLeft, kFaceTop, kFaceWidth, kFaceHeight, kFace);
	if (const AppPanel &app = appPanel(watch.shown); app.face != nullptr) {
		app.face(out, font, screen, watch, text);
	} else {
		writeLetters(out, font, plain("NOT THERE YET"), kFaceLeft + 4, kFaceTop + 4, kDim, kShadow);
	}
	return out;
}

}  // namespace pt::apps
