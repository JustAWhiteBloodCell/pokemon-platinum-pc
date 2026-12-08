#include "apps/trade_screen.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace pt::apps {

namespace {

enum class Kind : std::uint8_t { Music, Phase, Sound, GivenCry, ReceivedCry, Message, Clear, Fanfare, End };
inline constexpr std::size_t kKinds = 9;

struct Event {
	std::uint32_t frame = 0;  // from the demo's first frame
	Kind kind = Kind::Sound;
	std::uint16_t value = 0;  // the phase, sequence or message entry
};

constexpr std::uint16_t kSend = 1704, kBounce = 1510, kWave = 1710, kWavesEnd = 1712, kLeave = 1708, kFlash = 1709,
						kCross = 1705, kArrive = 1707;

// The harness's timeline (trade.md, The demo): a message shows 4 frames after the game prints it.
constexpr std::array kEvents{
	Event{0, Kind::Music, kTradeMusic},
	Event{2, Kind::Phase, 0},
	Event{68, Kind::Message, 0},
	Event{187, Kind::GivenCry},
	Event{191, Kind::Message, 1},
	Event{312, Kind::Clear},
	Event{353, Kind::Sound, kSend},
	Event{427, Kind::Sound, kBounce},
	Event{455, Kind::Sound, kBounce},
	Event{471, Kind::Sound, kBounce},
	Event{537, Kind::Phase, 1},
	Event{543, Kind::Sound, kWave},
	Event{603, Kind::Sound, kWave},
	Event{663, Kind::Sound, kWave},
	Event{723, Kind::Sound, kWave},
	Event{867, Kind::Sound, kWavesEnd},
	Event{1157, Kind::Phase, 2},
	Event{1183, Kind::Sound, kLeave},
	Event{1345, Kind::Sound, kFlash},
	Event{1405, Kind::Phase, 3},
	Event{1490, Kind::Sound, kCross},
	Event{1528, Kind::Phase, 4},
	Event{1570, Kind::Sound, kArrive},
	Event{1778, Kind::Phase, 5},
	Event{1863, Kind::Sound, kWave},
	Event{1923, Kind::Sound, kWave},
	Event{1983, Kind::Sound, kWave},
	Event{2103, Kind::Phase, 6},
	Event{2231, Kind::Sound, kBounce},
	Event{2281, Kind::ReceivedCry},
	Event{2369, Kind::Fanfare},
	Event{2371, Kind::Message, 2},
	Event{2645, Kind::Message, 3},
	Event{2766, Kind::Clear},
	Event{kTradeFrames, Kind::End},
};

using Handler = void (*)(TradeScreen &, std::uint16_t);

constexpr std::array<Handler, kKinds> kHandlers{
	[](TradeScreen &s, std::uint16_t v) { s.music = v; },
	[](TradeScreen &s, std::uint16_t v) {
		s.phase = static_cast<std::uint8_t>(v);
		s.phaseFrame = 0;
	},
	[](TradeScreen &s, std::uint16_t v) { s.sounds.push_back(v); },
	[](TradeScreen &s, std::uint16_t) { s.cries.push_back(s.given); },
	[](TradeScreen &s, std::uint16_t) { s.cries.push_back(s.received); },
	[](TradeScreen &s, std::uint16_t v) { s.message = static_cast<std::uint8_t>(v); },
	[](TradeScreen &s, std::uint16_t) { s.message.reset(); },
	[](TradeScreen &s, std::uint16_t) {
		s.fanfare = true;
		s.sounds.push_back(kTradeFanfare);
	},
	[](TradeScreen &s, std::uint16_t) { s.done = true; },
};

// A fade (trade.md, The demo): from `first` on, a step every kFadeStepFrames frames moves the level from `from` to
// `to` in `steps` steps. The level is kept in 4096ths and moves by (to - from) / steps each step, rounded toward zero;
// the shown level is its whole part, and the last step lands on `to`.
struct Fade {
	std::uint32_t first = 0;
	TradeFade toward = TradeFade::Black;
	std::uint8_t from = 0, to = 0, steps = 1;
};
constexpr std::uint32_t kFadeStepFrames = 2;
constexpr std::int32_t kFadeOne = 4096;
constexpr std::uint8_t kFull = 16;
constexpr auto kBlack = TradeFade::Black, kWhite = TradeFade::White;

// The harness's fades in order (trade_swap.py, engine A's master brightness); black before the first.
constexpr std::array kFades{
	Fade{10, kBlack, kFull, 0, 16},  Fade{461, kBlack, 0, kFull, 24},  Fade{545, kBlack, kFull, 0, 8},
	Fade{1147, kWhite, 0, kFull, 4}, Fade{1163, kWhite, kFull, 0, 3},  Fade{1371, kWhite, 0, kFull, 16},
	Fade{1414, kWhite, kFull, 0, 8}, Fade{1494, kWhite, 0, kFull, 16}, Fade{1534, kWhite, kFull, 0, 8},
	Fade{1744, kWhite, 0, kFull, 16}, Fade{1785, kWhite, kFull, 0, 8}, Fade{2085, kBlack, 0, kFull, 8},
	Fade{2111, kBlack, kFull, 0, 16}, Fade{2789, kBlack, 0, kFull, 16},
};

}  // namespace

bool tradeOnTop(std::uint32_t frame) {
	// Engine A's frames on the top screen, the first and the one after the last: a frame after the register says so
	// (trade.md, The demo), as the screens show it.
	struct Span {
		std::uint32_t first = 0, end = 0;
	};
	constexpr std::array kOnTop{Span{759, 1158}, Span{1201, 1708}, Span{1780, kTradeFrames}};
	return std::ranges::any_of(kOnTop, [&](const Span &s) { return frame >= s.first && frame < s.end; });
}

TradeBrightness tradeBrightness(std::uint32_t frame) {
	const Fade *on = nullptr;
	for (const Fade &f : kFades) {
		if (f.first <= frame) {
			on = &f;
		}
	}
	if (on == nullptr) {
		return {TradeFade::Black, kFull};
	}
	const std::uint32_t step = (frame - on->first) / kFadeStepFrames + 1;
	if (step >= on->steps) {
		return {on->toward, on->to};
	}
	const std::int32_t each = (std::int32_t{on->to} - on->from) * kFadeOne / on->steps;
	const std::int32_t level = (std::int32_t{on->from} * kFadeOne + each * static_cast<std::int32_t>(step)) / kFadeOne;
	return {on->toward, static_cast<std::uint8_t>(level)};
}

void stepTrade(TradeScreen &screen) {
	screen.sounds.clear();
	screen.cries.clear();
	if (screen.done) {
		return;
	}
	++screen.phaseFrame;
	for (const Event &e : kEvents) {
		if (e.frame == screen.frame) {
			kHandlers[static_cast<std::size_t>(e.kind)](screen, e.value);
		}
	}
	if (!screen.done) {
		++screen.frame;
	}
}

}  // namespace pt::apps
