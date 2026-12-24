#include "apps/time_machine_screen.h"

#include <algorithm>
#include <format>
#include <optional>

#include "apps/menu_draw.h"
#include "apps/naming_screen.h"

namespace pt::apps {

namespace {

using input::Action;

constexpr std::size_t kJump = 10;  // L and R

constexpr std::uint16_t rgb15(int r, int g, int b) { return static_cast<std::uint16_t>(r | g << 5 | b << 10); }
constexpr std::uint16_t kBack = rgb15(3, 4, 6), kInk = rgb15(31, 31, 31), kShadow = rgb15(10, 10, 12), kDim = rgb15(19, 20, 23),
						kLit = rgb15(31, 17, 2), kRail = rgb15(9, 12, 20);

int width(const formats::Font &font, std::string_view words, std::vector<std::uint16_t> &codes) {
	codes.clear();
	for (const char c : words) {
		if (const auto code = typedCode(static_cast<unsigned char>(c))) {
			codes.push_back(*code);
		}
	}
	return static_cast<int>(lettersWidth(font, codes));
}

void fill(render::Picture &out, int x0, int y0, int w, int h, std::uint16_t color) {
	for (int y = y0; y < y0 + h; ++y) {
		for (int x = x0; x < x0 + w; ++x) {
			putPixel15(out, x, y, color);
		}
	}
}

}  // namespace

TimeAsk stepTimeScreen(TimeScreen &s, const input::Actions &pressed) {
	const auto has = [&](Action a) { return input::has(pressed, a); };
	if (has(Action::Cancel) || has(Action::Rewind)) {
		return TimeAsk::Close;
	}
	if (has(Action::Item)) {
		return TimeAsk::Keep;
	}
	if (has(Action::Down) && s.source + 1 < s.sources) {
		++s.source;
		return TimeAsk::Source;
	}
	if (has(Action::Up) && s.source > 0) {
		--s.source;
		return TimeAsk::Source;
	}
	if (s.moments.empty()) {
		return TimeAsk::None;
	}
	if (has(Action::Confirm)) {
		return TimeAsk::Go;
	}
	const std::size_t back = has(Action::L) ? kJump : has(Action::Left) ? 1 : 0;
	const std::size_t on = has(Action::R) ? kJump : has(Action::Right) ? 1 : 0;
	if (back != 0 || on != 0) {
		s.at = std::min(s.at - std::min(s.at, back) + on, s.moments.size() - 1);
		s.notice.clear();
	}
	return TimeAsk::None;
}

std::string agoWords(std::uint64_t steps) {
	const std::uint64_t seconds = steps / kPlayStepsPerSecond, minutes = seconds / 60, hours = minutes / 60;
	if (hours > 0) {
		return std::format("{} h {} min ago", hours, minutes % 60);
	}
	if (minutes > 0) {
		return std::format("{} min {} s ago", minutes, seconds % 60);
	}
	return std::format("{} s ago", seconds);
}

render::Picture timePanel(const formats::Font &font, const TimeScreen &s, std::span<const std::uint16_t> place) {
	constexpr int kWidth = static_cast<int>(kTimePanel.width), kHeight = static_cast<int>(kTimePanel.height);
	constexpr int kMargin = 6, kFirstLine = 6, kLine = 15, kRailTop = 2, kRailHeight = 2, kMark = 4;
	render::Picture out{kTimePanel, {}};
	out.rgba.assign(std::size_t{kTimePanel.width} * kTimePanel.height * render::kRgbaBytes, 0);
	fill(out, 0, 0, kWidth, kHeight, kBack);
	std::vector<std::uint16_t> codes;
	const auto left = [&](std::string_view words, int line, std::uint16_t ink) {
		(void)width(font, words, codes);
		writeLetters(out, font, codes, kMargin, kFirstLine + kLine * line, ink, kShadow);
	};
	const auto right = [&](std::string_view words, int line, std::uint16_t ink) {
		const int x = kWidth - kMargin - width(font, words, codes);
		writeLetters(out, font, codes, x, kFirstLine + kLine * line, ink, kShadow);
	};
	const std::string from = s.source == 0 ? "" : std::format("Left behind {} of {}", s.source, s.sources - 1);
	if (s.moments.empty()) {
		left(from.empty() ? "No moment is kept yet" : from, 0, kInk);
	} else {
		// The rail: where the moment is among those of the list.
		fill(out, kMargin, kRailTop, kWidth - 2 * kMargin, kRailHeight, kRail);
		const auto last = static_cast<int>(s.moments.size()) - 1;
		const int span = kWidth - 2 * kMargin - kMark;
		fill(out, kMargin + (last == 0 ? 0 : span * static_cast<int>(s.at) / last), kRailTop, kMark, kRailHeight, kLit);
		const Moment &m = s.moments[s.at];
		left(agoWords(s.now - std::min(s.now, m.step)), 0, kInk);
		const int x = kWidth - kMargin - static_cast<int>(lettersWidth(font, place));
		writeLetters(out, font, place, x, kFirstLine, kInk, kShadow);
		const bool savedSince = m.place.saves < s.saves;
		left(!from.empty() ? from : savedSince ? "Your save on disk stays as it is" : m.place.battle ? "In a battle" : "", 1,
			 savedSince ? kLit : kDim);
		right(std::format("{} of {}", s.at + 1, s.moments.size()), 1, kDim);
	}
	left(s.notice.empty() ? "Confirm go back   Item keep   Cancel return" : s.notice, 2, s.notice.empty() ? kDim : kLit);
	return out;
}

}  // namespace pt::apps
