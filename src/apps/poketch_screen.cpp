#include "apps/poketch_screen.h"

#include "apps/menu_draw.h"
#include "apps/poketch_parts.h"

namespace pt::apps {

using input::Action;
using namespace poketch_parts;

namespace {

// The panel's left edge on the DS screen's picture.
constexpr int kPanelLeft = static_cast<int>(kScreenWidth - kPoketchWidth);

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
		screen.counter = 0;
		screen.heads.reset();
		screen.mood.reset();
		return {.page = true, .next = input::has(pressed, Action::WatchNext)};
	}
	if (screen.focused && input::has(pressed, Action::Cancel)) {
		screen.focused = false;
		return {};
	}
	const AppPanel &app = appPanel(watch.shown);
	if (app.step == nullptr) {
		return {};
	}
	Mouse mouse{std::nullopt, pointer.moved, pointer.clicked, pointer.held};
	if (pointer.at) {
		mouse.at = std::array<int, 2>{static_cast<int>((*pointer.at)[0] * kScreenWidth) - kPanelLeft,
									  static_cast<int>((*pointer.at)[1] * kScreenHeight) - static_cast<int>(kPoketchTop)};
	}
	return app.step(screen, app, screen.focused ? pressed : input::Actions{}, mouse);
}

std::uint8_t moodOf(std::uint8_t friendship) {
	std::uint8_t mood = 0;
	for (const std::uint8_t edge : kMoodEdges) {
		mood = static_cast<std::uint8_t>(mood + (friendship >= edge ? 1 : 0));
	}
	return mood;
}

void tossed(PoketchScreen &screen, bool heads) { screen.heads = heads; }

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
