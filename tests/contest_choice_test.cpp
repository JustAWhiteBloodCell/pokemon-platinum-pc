// How a computer picks its Acting move and judge (docs/design/contest.md, Acting): synthetic rules, the draws
// replayed with the same generator.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "rom_fixture.h"
#include "sim/contest_choice.h"

using namespace pt;
using test::failures;

namespace {

namespace sa = sim::contest::acting;
namespace sc = sim::contest;

constexpr std::uint8_t kCool = 0, kBeauty = 1;
constexpr std::uint8_t kOwnKindCondition = 15, kJudgeAt40 = 20;
constexpr std::uint8_t kNormal = 0, kMaster = 3;
constexpr std::uint32_t kSeed = 0x2468;

struct Replay {
	std::array<std::uint16_t, 4> moves{};
	std::array<std::uint16_t, 3> judges{};
	std::uint8_t avoid = 0;
	sim::Lcg after;
};

Replay replay(bool avoid) {
	sim::Lcg g{kSeed};
	Replay r;
	for (auto &m : r.moves) {
		m = g.next();
	}
	for (auto &j : r.judges) {
		j = g.next();
	}
	if (avoid) {
		r.avoid = static_cast<std::uint8_t>(g.next() & 0xFF);
	}
	r.after = g;
	return r;
}

std::size_t larger(const std::array<std::uint16_t, 3> &d, std::array<bool, 3> among) {
	std::size_t out = 3;
	for (std::size_t i = 0; i < 3; ++i) {
		if (among[i] && (out == 3 || d[i] > d[out])) {
			out = i;
		}
	}
	return out;
}

const std::array<sa::Known, 4> kMoves{{{.move = 10, .effect = 0, .kind = kCool},
									   {.move = 11, .effect = 0, .kind = kBeauty},
									   {.move = 12, .effect = 4, .kind = kBeauty},
									   {.move = 0}}};

sa::Rule rule(std::uint8_t condition, std::uint8_t target, std::int8_t judges) {
	return {.position = 1, .condition = condition, .target = target, .judges = judges, .points = {10, 0, 5, 0}};
}

void reads() {
	std::vector<std::uint8_t> t(sa::kRules * sa::kRuleRecord);
	t[0] = 2;
	t[1] = 15;
	t[2] = 0xF0;
	t[3] = 0xFE;
	t[4] = 0x9C;
	t[5] = 0xFF;
	auto r = sa::readRules(t);
	PT_CHECK(r && r->size() == sa::kRules && (*r)[0].position == 2 && (*r)[0].judges == -2 &&
			 (*r)[0].points[0] == -100);
	t.pop_back();
	PT_CHECK(!sa::readRules(t));
}

void choices() {
	sa::BasePoints base{};
	base.fill(10);
	const sa::Round round{.category = kCool};
	// Own-kind moves get 10 + 5 at skill 2, no judge: the cool move. No judge is pleased, so one more draw; at
	// Master it never turns away, and the judge is the larger judge draw.
	const std::vector<sa::Rule> own{rule(kOwnKindCondition, sa::kOwnKindMoves, 0)};
	sc::Draws d{kSeed};
	auto c = sa::computerChoice(round, {.entrant = 0, .skill = 2, .rank = kMaster}, kMoves, own, base, d);
	auto want = replay(true);
	PT_CHECK(c && c->move == 10 && c->judge == larger(want.judges, {true, true, true}));
	PT_CHECK(d.field() == want.after.state);

	// A judge at 40 is named, and judge mode 1 gives it the points: judge 0, and no more draw.
	sa::Round high = round;
	high.voltage = {40, 0, 0};
	const std::vector<sa::Rule> named{rule(kJudgeAt40, sa::kOwnKindMoves, 1)};
	sc::Draws d2{kSeed};
	c = sa::computerChoice(high, {.entrant = 0, .skill = 0, .rank = kNormal}, kMoves, named, base, d2);
	PT_CHECK(c && c->move == 10 && c->judge == 0 && d2.field() == replay(false).after.state);
	// Modes 2 and 3 give the points to the judges not named: 1 or 2, by the larger draw.
	const std::vector<sa::Rule> others{rule(kJudgeAt40, sa::kOwnKindMoves, 2)};
	sc::Draws d3{kSeed};
	c = sa::computerChoice(high, {.entrant = 0, .skill = 0, .rank = kNormal}, kMoves, others, base, d3);
	PT_CHECK(c && c->judge == larger(replay(false).judges, {false, true, true}));

	// Last turn's move is skipped: the beauty moves, equal at 0, by the larger move draw.
	sa::Round later = round;
	later.turn = 1;
	later.lastMove[0] = 10;
	sc::Draws d4{kSeed};
	c = sa::computerChoice(later, {.entrant = 0, .skill = 2, .rank = kMaster}, kMoves, own, base, d4);
	const auto& m = replay(true).moves;
	PT_CHECK(c && c->move == (m[1] >= m[2] ? 11 : 12));

	// At Normal rank, an avoidance byte under 230 puts the player's judge 100 down.
	sc::Draws d5{kSeed};
	c = sa::computerChoice(round, {.entrant = 0, .skill = 0, .rank = kNormal, .playerJudge = 1}, kMoves, own, base,
						   d5);
	want = replay(true);
	const bool avoids = want.avoid < 230;
	PT_CHECK(c && c->judge == larger(want.judges, {true, !avoids, true}));

	// A condition past the table is refused.
	const std::vector<sa::Rule> bad{rule(29, sa::kOwnKindMoves, 0)};
	PT_CHECK(!sa::computerChoice(round, {}, kMoves, bad, base, d));
}

// With the player's ROM: the rules by position (44, 43, 40 and 38 for 1-4, as the explainer counted), conditions
// 1-28, and the effects' base points 0-30.
void playersRom() {
	const char *path = std::getenv("PT_ROM");
	if (path == nullptr) {
		std::printf("contest_choice_test: PT_ROM not set, the player's ROM not read\n");
		return;
	}
	auto image = rom::Image::load(path);
	PT_CHECK(image.has_value());
	if (!image) {
		return;
	}
	auto rules = rom::codeAt(*image, sa::kRulesTable, sa::kRules * sa::kRuleRecord).and_then(sa::readRules);
	PT_CHECK(rules.has_value());
	if (rules) {
		std::array<int, 5> byPosition{};
		for (const sa::Rule &r : *rules) {
			PT_CHECK(r.position >= 1 && r.position <= 4 && r.condition >= 1 && r.condition <= 28);
			++byPosition[r.position % byPosition.size()];
		}
		PT_CHECK((byPosition == std::array<int, 5>{0, 44, 43, 40, 38}));
	}
	auto base = rom::codeAt(*image, sa::kEffectTable, sa::kEffects * sa::kEffectRecord).and_then(sa::readBasePoints);
	PT_CHECK(base && std::ranges::all_of(*base, [](std::int8_t b) { return b >= 0 && b <= 30 && b % 10 == 0; }));
	std::printf("contest_choice_test: the player's ROM: %zu rules\n", rules ? rules->size() : 0);
}

}  // namespace

int main() {
	reads();
	choices();
	playersRom();
	return test::finish("contest_choice_test");
}
