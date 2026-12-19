// The Pokétch's kitchen timer and dot artist (docs/design/poketch.md, The panel).

#include "apps/poketch_parts.h"

#include <algorithm>

#include "apps/menu_draw.h"

namespace pt::apps::poketch_parts {

namespace {

using input::Action;

// The timer: an up button over each digit, a down button under it, and GO (start or stop) and RESET below.
constexpr int kTimerDigitLeft = 11, kTimerDigitGap = 6, kTimerDigitTop = 34;
constexpr Buttons kTimerKeys{4, 3, kTimerDigitLeft, 22, kDigitWidth, 10, 30};
constexpr int kGo = 8, kReset = 9;  // the third row's first two
constexpr std::array<std::uint8_t, 4> kDigitTops{9, 9, 5, 9};

std::uint32_t timerSeconds(const KitchenTimer &t) {
	constexpr std::uint32_t kMinute = 60;
	return (t.digits[0] * 10u + t.digits[1]) * kMinute + t.digits[2] * 10u + t.digits[3];
}

void kitchenTimer(render::Picture &out, const formats::Font &font, const PoketchScreen &screen,
				  const script::watch::Watch &, const PoketchText &) {
	const KitchenTimer &t = screen.timer;
	std::array<std::uint8_t, 4> shown = t.digits;
	if (t.running || t.left > 0) {
		constexpr std::uint32_t kMinute = 60;
		const std::uint32_t seconds = (t.left + kStepsPerSecond - 1) / kStepsPerSecond;
		shown = {static_cast<std::uint8_t>(seconds / kMinute / 10 % 10), static_cast<std::uint8_t>(seconds / kMinute % 10),
				 static_cast<std::uint8_t>(seconds % kMinute / 10), static_cast<std::uint8_t>(seconds % 10)};
	}
	for (int k = 0; k < 4; ++k) {
		digit(out, kTimerKeys.x(k), kTimerDigitTop, shown[static_cast<std::size_t>(k)]);
	}
	const int colon = kTimerKeys.x(2) - kTimerDigitGap / 2 - 1;
	fill(out, colon, kTimerDigitTop + kDigitHeight / 3, 2, 2, kMark);
	fill(out, colon, kTimerDigitTop + 2 * kDigitHeight / 3, 2, 2, kMark);
	for (int k = 0; k <= kReset; ++k) {
		const int x = kTimerKeys.x(k), y = kTimerKeys.y(k);
		if (screen.focused && k == screen.button) {
			fill(out, x - 1, y - 1, kTimerKeys.width + 2, kTimerKeys.height + 2, kFocusEdge);
		}
		fill(out, x, y, kTimerKeys.width, kTimerKeys.height, t.rang ? kHpLow : kKey);
		// An up button's mark points up, a down button's down; GO and RESET are plain.
		if (k < kGo) {
			const int tip = k < 4 ? y + 2 : y + kTimerKeys.height - 3;
			fill(out, x + kTimerKeys.width / 2 - 1, tip, 2, 2, kMark);
		}
	}
	writeLetters(out, font, plain(t.running ? "STOP" : "GO"), kTimerKeys.x(kGo), kTimerKeys.y(kGo) + kTimerKeys.height,
				 kMark, kFace);
}

PoketchAsk timerPress(PoketchScreen &screen, int button) {
	KitchenTimer &t = screen.timer;
	t.rang = false;
	if (button == kGo) {
		if (t.running) {
			t.running = false;
		} else if (t.left > 0) {
			t.running = true;
		} else if (timerSeconds(t) > 0) {
			t.left = timerSeconds(t) * kStepsPerSecond;
			t.running = true;
		}
	} else if (button == kReset) {
		t.running = false;
		t.left = 0;
	} else if (button < kGo && !t.running && t.left == 0) {
		const auto d = static_cast<std::size_t>(button % 4);
		const std::uint8_t top = kDigitTops[d];
		if (button < 4) {
			t.digits[d] = t.digits[d] >= top ? std::uint8_t{0} : static_cast<std::uint8_t>(t.digits[d] + 1);
		} else {
			t.digits[d] = t.digits[d] == 0 ? top : static_cast<std::uint8_t>(t.digits[d] - 1);
		}
	}
	return {};
}

// The dot artist: kDotColumns by kDotRows dots of kDotSize pixels, in four shades, lightest first.
constexpr int kDotColumns = 24, kDotRows = 20, kDotSize = 3, kDotLeft = 12, kDotTop = 26;
constexpr Buttons kDots{kDotColumns, kDotRows, kDotLeft, kDotTop, kDotSize, kDotSize, 0};
constexpr std::array<std::uint16_t, 4> kShades{kFace, rgb15(15, 18, 14), rgb15(9, 11, 8), kMark};
constexpr int kBitsPerDot = 2, kDotsPerByte = 4;

std::uint8_t shadeAt(const script::watch::Watch &watch, int n) {
	const auto byte = static_cast<std::size_t>(n / kDotsPerByte);
	return byte < watch.dots.size()
			   ? static_cast<std::uint8_t>((watch.dots[byte] >> (kBitsPerDot * (n % kDotsPerByte))) & 3)
			   : std::uint8_t{0};
}

void dotArtist(render::Picture &out, const formats::Font &, const PoketchScreen &screen, const script::watch::Watch &watch,
			   const PoketchText &) {
	for (int n = 0; n < kDots.count(); ++n) {
		fill(out, kDots.x(n), kDots.y(n), kDotSize, kDotSize, kShades[shadeAt(watch, n)]);
	}
	if (screen.focused) {
		const int n = screen.button;
		fill(out, kDots.x(n), kDots.y(n), kDotSize, 1, kFocusEdge);
		fill(out, kDots.x(n), kDots.y(n) + kDotSize - 1, kDotSize, 1, kFocusEdge);
	}
}

PoketchAsk dotPress(PoketchScreen &, int n) { return {.dot = static_cast<std::uint16_t>(n + 1)}; }

// A dot changes once as the held pen comes onto it, and again only on a fresh press (the explainer's reading).
PoketchAsk stepDots(PoketchScreen &screen, const AppPanel &app, const input::Actions &pressed, const Mouse &mouse) {
	const std::optional<int> at = mouse.at ? app.buttons.at((*mouse.at)[0], (*mouse.at)[1]) : std::nullopt;
	if (!mouse.held && !mouse.clicked) {
		screen.lastDot.reset();
	} else if (at && (mouse.clicked || screen.lastDot != *at)) {
		screen.lastDot = static_cast<std::uint16_t>(*at);
		screen.button = static_cast<std::uint8_t>(*at);
		return dotPress(screen, *at);
	}
	steer(screen.button, app.buttons, pressed);
	if (input::has(pressed, Action::Confirm)) {
		return dotPress(screen, screen.button);
	}
	return {};
}

// The move tester: for each of its three types, previous and next arrows and the type's name; the result below.
constexpr Buttons kTesterArrows{2, 3, 8, 24, 12, 14, 12};
constexpr int kTypeNameLeft = 40, kResultTop = 100;
constexpr std::array<std::string_view, 6> kResultWords{"NO EFFECT", "x 1/4", "x 1/2", "x 1", "x 2", "x 4"};
// The list's length for each of the three: the second target type may also be none.
constexpr std::array<std::uint8_t, 3> kTesterChoices{kTypes, kTypes, kTypes + 1};

std::uint8_t listed(const PoketchText &text, std::uint8_t at) {
	return at < text.typeList.size() ? text.typeList[at] : kNoType;
}

void moveTester(render::Picture &out, const formats::Font &font, const PoketchScreen &screen, const script::watch::Watch &,
				const PoketchText &text) {
	static constexpr std::array<std::string_view, 6> kLabels{"<", ">", "<", ">", "<", ">"};
	for (int k = 0; k < kTesterArrows.count(); ++k) {
		if (screen.focused && k == screen.button) {
			fill(out, kTesterArrows.x(k) - 1, kTesterArrows.y(k) - 1, kTesterArrows.width + 2, kTesterArrows.height + 2,
				 kFocusEdge);
		}
		fill(out, kTesterArrows.x(k), kTesterArrows.y(k), kTesterArrows.width, kTesterArrows.height, kKey);
		writeLetters(out, font, plain(kLabels[static_cast<std::size_t>(k)]), kTesterArrows.x(k) + 3,
					 kTesterArrows.y(k) - 1, kMark, kKey);
	}
	for (std::size_t row = 0; row < screen.tester.at.size(); ++row) {
		const std::uint8_t type = listed(text, screen.tester.at[row]);
		const int y = kTesterArrows.y(static_cast<int>(2 * row)) - 1;
		if (type < text.typeNames.size()) {
			writeLetters(out, font, clipped(font, text.typeNames[type], kFaceWidth - kTypeNameLeft), kTypeNameLeft, y,
						 kMark, kFace);
		} else {
			writeLetters(out, font, plain("-"), kTypeNameLeft, y, kMark, kFace);
		}
	}
	if (text.typeChart.size() >= std::size_t{kTypes} * kTypes) {
		const auto &at = screen.tester.at;
		const std::uint8_t result =
			effectiveness(text.typeChart, listed(text, at[0]), listed(text, at[1]), listed(text, at[2]));
		writeLetters(out, font, plain(kResultWords[result]), kFaceLeft + 4, kResultTop, kMark, kFace);
	}
}

PoketchAsk testerPress(PoketchScreen &screen, int button) {
	const auto row = static_cast<std::size_t>(button / 2);
	const std::uint8_t choices = kTesterChoices[row];
	std::uint8_t &at = screen.tester.at[row];
	at = button % 2 == 1 ? static_cast<std::uint8_t>((at + 1) % choices)
						 : static_cast<std::uint8_t>((at + choices - 1) % choices);
	return {};
}

// The trainer counter: the Poké Radar's chain now, then its three best chains, species and length.
constexpr int kChainDigits = 4, kChainTop = 26, kBestTop = 62, kLengthLeft = 64;
constexpr std::uint16_t kChainShown = 9'999;

void trainerCounter(render::Picture &out, const formats::Font &font, const PoketchScreen &, const script::watch::Watch &,
					const PoketchText &text) {
	const std::uint16_t chain = std::min(text.chain, kChainShown);
	const int width = kChainDigits * kDigitWidth + (kChainDigits - 1) * kDigitGap;
	int x = kFaceLeft + (kFaceWidth - width) / 2;
	for (int place = 1000; place >= 1; place /= 10) {
		digit(out, x, kChainTop, static_cast<std::uint8_t>(chain / place % 10));
		x += kDigitWidth + kDigitGap;
	}
	for (std::size_t k = 0; k < text.bestChains.size(); ++k) {
		const auto [species, length] = text.bestChains[k];
		if (length == 0) {
			continue;
		}
		const int y = kBestTop + kRowHeight * static_cast<int>(k);
		if (species < text.speciesNames.size()) {
			writeLetters(out, font, clipped(font, text.speciesNames[species], kLengthLeft - kFaceLeft - 6),
						 kFaceLeft + 2, y, kMark, kFace);
		}
		writeLetters(out, font, numberCodes(length), kLengthLeft, y, kMark, kFace);
	}
}

// The matchup checker: the party's names; a press puts a member in the first place, then the second; a press with
// both filled starts again. With both, the Day Care's rule for them as a percentage.
constexpr Buttons kMatchupRows{1, 6, kFaceLeft, kRowTop - 1, kFaceWidth, kRowHeight - 2, 2};
constexpr int kPlaceMark = 4, kPercentTop = 106;

void matchupChecker(render::Picture &out, const formats::Font &font, const PoketchScreen &screen,
					const script::watch::Watch &, const PoketchText &text) {
	for (std::size_t k = 0; k < text.party.size() && k < 6; ++k) {
		const int y = kRowTop + kRowHeight * static_cast<int>(k);
		if (screen.focused && static_cast<int>(k) == screen.button) {
			fill(out, kFaceLeft, y - 1, 2, kRowHeight - 2, kFocusEdge);
		}
		if (screen.pair[0] == k || screen.pair[1] == k) {
			fill(out, kFaceLeft + kFaceWidth - kPlaceMark - 2, y + 4, kPlaceMark, kPlaceMark, kMark);
		}
		const PoketchMember &m = text.party[k];
		writeLetters(out, font, m.egg ? plain("EGG") : m.name, kFaceLeft + 4, y - 2, kMark, kFace);
	}
	const auto &[a, b] = screen.pair;
	if (a && b && *a < text.matchups.size() && *b < text.matchups[*a].size()) {
		const std::uint8_t level = std::min<std::uint8_t>(text.matchups[*a][*b], kMatchupPercents.size() - 1);
		auto words = numberCodes(kMatchupPercents[level]);
		const auto percent = plain("%");
		words.insert(words.end(), percent.begin(), percent.end());
		writeLetters(out, font, words, kFaceLeft + 4, kPercentTop, kMark, kFace);
	}
}

PoketchAsk matchupPress(PoketchScreen &screen, int member) {
	auto &[a, b] = screen.pair;
	const auto m = static_cast<std::uint8_t>(member);
	if (!a || (a && b)) {
		a = m;
		b.reset();
	} else if (*a != m) {
		b = m;
	}
	return {};
}

}  // namespace

void countDown(KitchenTimer &t) {
	if (!t.running) {
		return;
	}
	if (t.left > 0) {
		--t.left;
	}
	if (t.left == 0) {
		t.running = false;
		t.rang = true;
	}
}

AppPanel kitchenTimerPanel() { return {kitchenTimer, kTimerKeys, timerPress, stepButtons}; }
AppPanel dotArtistPanel() { return {dotArtist, kDots, dotPress, stepDots}; }
AppPanel moveTesterPanel() { return {moveTester, kTesterArrows, testerPress, stepButtons}; }
AppPanel trainerCounterPanel() { return {trainerCounter, {}, nullptr, nullptr}; }
AppPanel matchupCheckerPanel() { return {matchupChecker, kMatchupRows, matchupPress, stepButtons}; }

}  // namespace pt::apps::poketch_parts
