#include "apps/poketch_screen.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>
#include <vector>

#include "apps/menu_draw.h"
#include "apps/poketch_parts.h"

namespace pt::apps {

using input::Action;
using namespace poketch_parts;

namespace {

// One step of the roulette's turning.
void turn(Roulette &r) {
	using Phase = Roulette::Phase;
	switch (r.phase) {
	case Phase::Resting:
		return;
	case Phase::Spinning:
		r.speed = std::min(r.speed + kRouletteSpeedUp, kRouletteTopSpeed);
		break;
	case Phase::Stopping:
		r.speed = std::min(r.speed, kRouletteStopSpeed);
		if (r.delay == 0) {
			r.phase = Phase::Braking;
		} else {
			--r.delay;
		}
		break;
	case Phase::Braking:
		r.speed = r.speed > kRouletteBrake ? r.speed - kRouletteBrake : 0;
		if (r.speed == 0) {
			r.phase = Phase::Resting;
		}
		break;
	}
	r.angle = (r.angle + r.speed) % kRouletteTurn;
}

// The panel's left edge on the DS screen's picture.
constexpr int kPanelLeft = static_cast<int>(kScreenWidth - kPoketchWidth);

}  // namespace

PoketchAsk stepPoketch(PoketchScreen &screen, const input::Actions &pressed, const script::watch::Watch &watch,
					   const input::Pointer &pointer, const sim::clock::Moment &now) {
	screen.today = now;
	screen.marks = watch.marks;
	if (watch.shown == script::watch::App::Roulette) {
		turn(screen.roulette);
	}
	if (watch.shown == script::watch::App::KitchenTimer) {
		countDown(screen.timer);
	}
	if (!watch.given) {
		screen = {};
		screen.today = now;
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

std::uint8_t effectiveness(std::span<const std::int8_t> chart, std::uint8_t move, std::uint8_t first,
						   std::uint8_t second) {
	constexpr std::uint8_t kNormal = 3, kMost = 5, kLeast = 1;
	const auto cell = [&](std::uint8_t target) {
		const std::size_t at = std::size_t{move} * kTypes + target;
		return move < kTypes && target < kTypes && at < chart.size() ? chart[at] : std::int8_t{0};
	};
	const std::int8_t one = cell(first);
	if (one == kImmune) {
		return 0;
	}
	int result = kNormal + one;
	if (second != kNoType && second != first) {
		const std::int8_t two = cell(second);
		if (two == kImmune) {
			return 0;
		}
		result += two;
	}
	return static_cast<std::uint8_t>(std::clamp<int>(result, kLeast, kMost));
}

void stopped(PoketchScreen &screen, std::uint32_t draw) {
	constexpr std::uint32_t kDelayBits = 7;
	if (screen.roulette.phase == Roulette::Phase::Spinning) {
		screen.roulette.phase = Roulette::Phase::Stopping;
		screen.roulette.delay = static_cast<std::uint8_t>(draw & kDelayBits);
	}
}

std::uint8_t daysIn(const sim::clock::Moment &now) {
	constexpr std::array<std::uint8_t, 12> kDays{31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
	constexpr std::uint8_t kFebruary = 2, kLeapYears = 4;
	const std::uint8_t month = static_cast<std::uint8_t>(std::clamp<int>(now.month, 1, 12));
	// The clock's years are 2000-2099, where every fourth is a leap year.
	return static_cast<std::uint8_t>(kDays[month - 1u] + (month == kFebruary && now.year % kLeapYears == 0 ? 1 : 0));
}

std::uint8_t firstWeekday(const sim::clock::Moment &now) {
	constexpr int kWeek = 7;
	return static_cast<std::uint8_t>(((now.weekday - (now.day - 1)) % kWeek + kWeek) % kWeek);
}

namespace {

// The face in the color changer's kept set (docs/re/poketch-art.md, The colours): the DS loads the set's first row
// into the lower screen's palette row 0, and the clock paints its face in entry 4 and its digits in entry 1
// (`confirmed` by tools/harness/poketch_colours.py). The face's two middle shades take entries 15 and 8, the lighter
// and the darker of the row's other greys (`guess`).
constexpr std::size_t kFaceEntry = 4, kInkEntry = 1, kLightEntry = 15, kDarkEntry = 8;

std::array<std::uint8_t, render::kRgbaBytes> rgbaOf(std::uint16_t c) {
	render::Picture one{{1, 1}, std::vector<std::uint8_t>(render::kRgbaBytes)};
	putPixel15(one, 0, 0, c);
	std::array<std::uint8_t, render::kRgbaBytes> out{};
	std::copy(one.rgba.begin(), one.rgba.end(), out.begin());
	return out;
}

void tintFace(render::Picture &out, const std::array<std::uint16_t, kSetColors> &set) {
	const std::array<std::pair<std::uint16_t, std::size_t>, 5> kTints{{{kFace, kFaceEntry},
																		 {kMark, kInkEntry},
																		 {kKey, kLightEntry},
																		 {kShadeLight, kLightEntry},
																		 {kShadeDark, kDarkEntry}}};
	std::array<std::pair<std::array<std::uint8_t, render::kRgbaBytes>, std::uint16_t>, kTints.size()> swaps{};
	for (std::size_t k = 0; k < kTints.size(); ++k) {
		swaps[k] = {rgbaOf(kTints[k].first), set[kTints[k].second]};
	}
	for (int y = kFaceTop; y < kFaceTop + kFaceHeight; ++y) {
		for (int x = kFaceLeft; x < kFaceLeft + kFaceWidth; ++x) {
			const std::size_t at = (static_cast<std::size_t>(y) * kPoketchWidth + static_cast<std::size_t>(x)) *
								   render::kRgbaBytes;
			for (const auto &[from, to] : swaps) {
				if (std::equal(from.begin(), from.end(), out.rgba.begin() + static_cast<std::ptrdiff_t>(at))) {
					putPixel15(out, x, y, to);
					break;
				}
			}
		}
	}
}

}  // namespace

namespace {

constexpr std::uint8_t kBlack = 16;  // the darkness of black
// 305's fade of the DS's lower screen (`confirmed` by tools/harness/poketch_given.py): a brightness decrease on every
// layer, its darkness in 16ths by the frame from 305's; the Pokétch's layers come on at frames 8 and 13, while it is
// dark. The panel shows whole from the first black frame.
constexpr std::array<std::uint8_t, 18> kGivenDarkness{0, 0, 0, 8, 8, 16, 16, 16, 16, 16, 16, 16, 12, 12, 8, 8, 4, 4};

}  // namespace

void PoketchFade::step(bool given) {
	if (given && wasGiven_ == false) {
		sinceGiven_ = 0;
	} else if (sinceGiven_ && *sinceGiven_ < kGivenDarkness.size()) {
		++*sinceGiven_;
	}
	wasGiven_ = given;
}

std::optional<std::uint8_t> PoketchFade::darkness() const {
	if (!sinceGiven_ || *sinceGiven_ >= kGivenDarkness.size()) {
		return 0;
	}
	const auto firstBlack = static_cast<std::size_t>(std::ranges::find(kGivenDarkness, kBlack) - kGivenDarkness.begin());
	return *sinceGiven_ < firstBlack ? std::nullopt : std::optional(kGivenDarkness[*sinceGiven_]);
}

void darkenPicture(render::Picture &picture, std::uint8_t darkness) {
	for (std::size_t i = 0; darkness != 0 && i < picture.rgba.size(); ++i) {
		if (i % render::kRgbaBytes != render::kRgbaBytes - 1) {
			picture.rgba[i] = static_cast<std::uint8_t>(picture.rgba[i] - picture.rgba[i] * darkness / kBlack);
		}
	}
}

render::Picture poketchPicture(const formats::Font &font, const PoketchScreen &screen, const script::watch::Watch &watch,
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
	if (text.art != nullptr) {
		tintFace(out, text.art->colorSets[std::min<std::size_t>(watch.colour, kColorSets - 1)]);
	}
	return out;
}

}  // namespace pt::apps
