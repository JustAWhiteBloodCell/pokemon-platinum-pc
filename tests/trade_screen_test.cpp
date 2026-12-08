// The trade demo's timeline (trade.md, The demo): its phases, sounds, cries and messages at the harness's frames, and
// its end.
#include <cstdio>
#include <utility>
#include <vector>

#include "apps/trade_screen.h"
#include "rom_fixture.h"

using namespace pt;
using test::failures;

namespace {

void timeline() {
	apps::TradeScreen s;
	s.given = 387;
	s.received = 63;
	std::vector<std::pair<std::uint32_t, std::uint16_t>> sounds, cries;
	std::vector<std::pair<std::uint32_t, std::uint8_t>> phases;
	std::vector<std::uint32_t> shown;
	std::uint32_t steps = 0;
	for (; !s.done && steps < 4000; ++steps) {
		const std::uint8_t phase = s.phase;
		const auto message = s.message;
		const std::uint32_t at = s.frame;
		apps::stepTrade(s);
		for (const std::uint16_t q : s.sounds) {
			sounds.emplace_back(at, q);
		}
		for (const std::uint16_t c : s.cries) {
			cries.emplace_back(at, c);
		}
		if (s.phase != phase || at == 2) {
			phases.emplace_back(at, s.phase);
		}
		if (s.message != message) {
			shown.push_back(at);
		}
		if (at == 0) {
			PT_CHECK(s.music == apps::kTradeMusic);
		}
	}
	PT_CHECK(steps == apps::kTradeFrames + 1 && s.frame == apps::kTradeFrames);
	const std::vector<std::pair<std::uint32_t, std::uint8_t>> wantPhases{
		{2, 0}, {537, 1}, {1157, 2}, {1405, 3}, {1528, 4}, {1778, 5}, {2103, 6}};
	PT_CHECK(phases == wantPhases);
	const std::vector<std::pair<std::uint32_t, std::uint16_t>> wantCries{{187, 387}, {2281, 63}};
	PT_CHECK(cries == wantCries);
	using Heard = std::pair<std::uint32_t, std::uint16_t>;
	PT_CHECK(sounds.size() == 18 && (sounds.front() == Heard{353, 1704}) && (sounds[1] == Heard{427, 1510}));
	PT_CHECK((sounds[16] == Heard{2231, 1510}) && (sounds[17] == Heard{2369, apps::kTradeFanfare}) && s.fanfare);
	PT_CHECK((shown == std::vector<std::uint32_t>{68, 191, 312, 2371, 2645}) && s.message == 3);
	auto after = s;
	apps::stepTrade(after);
	PT_CHECK(after == s);
}

}  // namespace

int main() {
	timeline();
	return test::finish("trade_screen_test");
}
