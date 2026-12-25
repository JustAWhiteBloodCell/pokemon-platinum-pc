// A new day (docs/design/berries.md, A new day): the cases of tools/harness/day_change.py, which compared the game's
// save block from the start of the routine to its end.
#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "rom_fixture.h"
#include "sim/clock.h"
#include "sim/daily.h"

using namespace pt;

namespace {

constexpr std::uint16_t kCountdown = 0x403B, kLottery = 0x403C, kLotteryHigh = 0x403D, kDaily = 0x4041, kPick = 0x404E,
						kFifth = 0x405A;
constexpr std::uint16_t kMark = 0xBEEF, kTieredFrom = 0x997, kHouse = 414;
constexpr std::uint32_t kGroupOne = 0x0390F8F5;  // record 1's number in the harness's state; the others' are 0
constexpr script::TowerPoints kSaved{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
constexpr std::array<std::uint16_t, 12> kWatched{0x30E, 0x30F, 0x310, 0x311, 0x314, 0x315,
												 0x3B5, 0x3B6, 0x3B7, 0x3B8, 0x9AB, 0x9AC};

struct Case {
	std::uint32_t days;
	std::uint16_t tiered, zone;
	std::uint32_t seed;
	std::uint16_t daily;
	std::optional<std::uint16_t> pick, fifth;  // none: not written
	std::vector<std::uint16_t> cleared;        // of kWatched, 0x9AB and 0x9AC apart
	int draws;
};

script::ScriptState before(std::uint16_t tiered) {
	script::ScriptState s;
	const auto set = [&](std::uint16_t v, std::uint16_t value) { PT_CHECK(script::setVariable(s, v, value)); };
	const auto on = [&](std::uint16_t f) { PT_CHECK(script::setFlag(s, f, true)); };
	set(kCountdown, 5);
	set(kLotteryHigh, kMark);
	set(kPick, kMark);
	set(kFifth, kMark);
	for (const std::uint16_t f : kWatched) {
		on(f);
	}
	for (std::uint16_t i = 0; i < tiered; ++i) {
		on(static_cast<std::uint16_t>(kTieredFrom + i));
	}
	on(sim::clock::kFirstDailyFlag);
	on(sim::clock::kLastDailyFlag);
	on(sim::clock::kFirstDailyFlag - 1);
	s.groups = script::newGroupRecords();
	(*s.groups)[1].word = kGroupOne;
	return s;
}

void cases() {
	const std::vector<Case> all{
		{1, 8, kHouse, 0x13579BDF, 25, 255, 0, {0x30E, 0x311, 0x315, 0x3B7}, 7},
		{3, 0, kHouse, 0x1, 82, 255, 3, {0x311, 0x314, 0x3B5}, 7},
		{9, 12, kHouse, 0x2, 64, 11, 2, {0x30E, 0x30F, 0x3B5, 0x3B8}, 8},
		{1, 7, kHouse, 0x3, 47, 255, 0, {0x30E, 0x310, 0x3B8}, 7},
		{1, 11, kHouse, 0x4, 55, 8, 0, {0x310, 0x311, 0x315, 0x3B5}, 8},
		{1, 20, kHouse, 0x7, 2, 3, 1, {0x311, 0x314, 0x3B5}, 8},
		{1, 8, 457, 0x8, 10, {}, {}, {0x311, 0x3B5}, 5},
		{1, 8, 464, 0x9, 91, {}, {}, {0x30E, 0x30F, 0x315, 0x3B6}, 5},
		{1, 8, 291, 0xB, 55, 8, 0, {0x314, 0x3B5}, 8},
		{1, 8, 292, 0xF, 10, 7, 4, {0x3B8}, 8},
		{1, 8, 293, 0x4, 55, 8, 0, {0x315, 0x3B5}, 8},
		{1, 8, 256, 0xA, 73, 6, 1, {0x30E, 0x311}, 6}};
	for (const Case &c : all) {
		script::ScriptState s = before(c.tiered);
		sim::Lcg field{c.seed}, drawn{c.seed};
		PT_CHECK(sim::daily::pass(s, field, c.zone, c.days, {}));
		for (int i = 0; i < c.draws; ++i) {
			drawn.next();
		}
		PT_CHECK(field == drawn);
		PT_CHECK(script::variable(s, kDaily) == c.daily);
		PT_CHECK(script::variable(s, kPick) == c.pick.value_or(kMark) && script::variable(s, kFifth) == c.fifth.value_or(kMark));
		PT_CHECK(script::variable(s, kCountdown) == (c.days < 5 ? 5 - c.days : 0));
		for (const std::uint16_t f : kWatched) {
			const bool stepped = f == 0x9AB || f == 0x9AC;
			const bool clear = stepped ? c.pick.has_value() : std::ranges::contains(c.cleared, f);
			PT_CHECK(script::flag(s, f) == !clear);
		}
		PT_CHECK(script::flag(s, sim::clock::kFirstDailyFlag) == false && script::flag(s, sim::clock::kLastDailyFlag) == false);
		PT_CHECK(script::flag(s, sim::clock::kFirstDailyFlag - 1) == true);
	}
}

// The numbers after 1, 3 and 9 days, as the harness read them.
void numbers() {
	struct Numbers {
		std::uint32_t days, today, other;
		std::uint16_t lottery;
		std::uint32_t later;
	};
	for (const Numbers &n : {Numbers{1, 0x282055AA, 0x1, 0x5B5A, 0x97B51A13}, Numbers{3, 0x62AE5080, 0x714ACB3F, 0xE3BF, 0xC07B4281},
							 Numbers{9, 0xC6780A62, 0x37850CD9, 0xFE12, 0xA6AF4EAB}}) {
		script::ScriptState s = before(0);
		sim::Lcg field{1};
		PT_CHECK(sim::daily::pass(s, field, kHouse, n.days, kSaved));
		PT_CHECK(s.dayNumber == n.today);
		// The Tower's day seed changes in the save's record, and its other bytes stay (block 0 + 0x7238).
		script::TowerPoints want = kSaved;
		for (std::size_t i = 0; i < sizeof n.later; ++i) {
			want[script::kPointsDaySeed + i] = static_cast<std::uint8_t>(n.later >> 8 * i);
		}
		PT_CHECK(s.towerPoints == want);
		PT_CHECK((*s.groups)[1].word == n.today && (*s.groups)[0].word == n.other && (*s.groups)[5].word == n.other);
		PT_CHECK(script::variable(s, kLottery) == n.lottery && script::variable(s, kLotteryHigh) == kMark);
	}
	script::ScriptState none;  // no group records yet
	sim::Lcg field{1};
	PT_CHECK(sim::daily::pass(none, field, kHouse, 1, {}) && none.dayNumber == 1u);
	// The state's own Tower record goes before the save's.
	script::ScriptState own = before(0);
	own.towerPoints = script::TowerPoints{};
	(*own.towerPoints)[script::kPointsFlags] = 0x80;
	PT_CHECK(sim::daily::pass(own, field, kHouse, 1, kSaved) && (*own.towerPoints)[script::kPointsFlags] == 0x80);
	PT_CHECK((*own.towerPoints)[script::kPointsCounters] == 0 && (*own.towerPoints)[script::kPointsDaySeed] == 0x13);
}

}  // namespace

int main() {
	cases();
	numbers();
	return test::finish("daily_test");
}
