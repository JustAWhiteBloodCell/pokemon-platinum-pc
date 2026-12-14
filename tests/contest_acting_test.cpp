// The contest's Acting round (docs/design/contest.md, Acting): appeals, voltage, the share bonus, the next turn's
// order and the effects that change them, worked by hand from the explainer's reading. Synthetic base points.
#include <cstdint>
#include <vector>

#include "rom_fixture.h"
#include "sim/contest_acting.h"

using namespace pt;
using test::failures;

namespace {

namespace sa = sim::contest::acting;
namespace sc = sim::contest;

constexpr std::uint8_t kCoolKind = 0, kBeautyKind = 1, kCuteKind = 2;
constexpr std::uint8_t kPlain = 0, kFirst = 1, kKeeps = 7, kDoubles = 11, kShuffles = 14, kAllOnOne = 9, kIfLowest = 23;

sa::BasePoints base() {
	sa::BasePoints b{};
	b.fill(20);
	b[kShuffles] = 10;
	return b;
}

sa::Choice show(std::uint16_t move, std::uint8_t kind, std::uint8_t judge, std::uint8_t effect = kPlain) {
	return {.move = move, .effect = effect, .kind = kind, .judge = judge};
}

void reads() {
	std::vector<std::uint8_t> table(sa::kEffects * sa::kEffectRecord);
	table[4] = 30;
	table[sa::kEffectRecord + 4] = 10;
	auto b = sa::readBasePoints(table);
	PT_CHECK(b && (*b)[0] == 30 && (*b)[1] == 10 && (*b)[2] == 0);
	table.pop_back();
	PT_CHECK(!sa::readBasePoints(table));
}

void plainTurn() {
	sa::Round r{.category = 0, .specialJudge = 2};
	sc::Draws d{0};
	// Two cool moves to judge 0 (voltage 10, then 20), a beauty move (no change) and a cute one (down, held at 0) to
	// judge 1; each shares its judge with one other, +20.
	auto t = sa::playTurn(r, {show(1, kCoolKind, 0), show(2, kCoolKind, 0), show(3, kBeautyKind, 1),
							  show(4, kCuteKind, 1)},
						  base(), d);
	PT_CHECK(t && (t->appeal == std::array<int, sc::kEntrants>{40, 40, 40, 40}));
	PT_CHECK((r.voltage == std::array<std::int8_t, sa::kJudges>{20, 0, 0}));
	PT_CHECK((r.total == std::array<int, sc::kEntrants>{40, 40, 40, 40}));
	// Equal appeals: the later performer goes earlier.
	PT_CHECK((r.order == std::array<std::uint8_t, sc::kEntrants>{3, 2, 1, 0}) && r.turn == 1);
	// Last turn's move may not be shown again.
	PT_CHECK(!sa::mayShow(r, 0, 1) && sa::mayShow(r, 0, 5));
	PT_CHECK(!sa::playTurn(r, {show(1, kCoolKind, 0), show(6, kCoolKind, 0), show(7, 0, 1), show(8, 0, 1)}, base(), d));
	PT_CHECK(r.turn == 1);
}

void fullVoltage() {
	sa::Round r{.category = 0, .specialJudge = 2, .voltage = {0, 0, 40}};
	sc::Draws d{0};
	// Judge 2 fills at the special judge: +80, alone on it +30; the judge's voltage starts again at 0.
	auto t = sa::playTurn(r, {show(1, kCoolKind, 2), show(2, kBeautyKind, 0), show(3, kBeautyKind, 1),
							  show(4, kBeautyKind, 1)},
						  base(), d);
	PT_CHECK(t && t->appeal[0] == 20 + 80 + 30 && t->voltageBonus[0] == 80);
	PT_CHECK(r.voltage[2] == 0);
	// Lowest appeal first: 2 and 3 share judge 1 (40, the later first), 1 is alone on judge 0 (50), then 0 (130).
	PT_CHECK((r.order == std::array<std::uint8_t, sc::kEntrants>{3, 2, 1, 0}));
	r = sa::Round{.category = 0, .specialJudge = 2, .voltage = {40, 0, 0}};
	t = sa::playTurn(r, {show(1, kCoolKind, 0), show(2, kBeautyKind, 1), show(3, kBeautyKind, 1),
						 show(4, kBeautyKind, 2)},
					 base(), d);
	PT_CHECK(t && t->voltageBonus[0] == 50);
}

void effects() {
	sc::Draws d{0};
	sa::Round r{.category = 0};
	// Effect 1: first next turn though its appeal is the highest; effect 11: next turn's appeal doubles; effect 7
	// keeps its move open.
	auto t = sa::playTurn(r, {show(1, kBeautyKind, 0, kFirst), show(2, kBeautyKind, 1, kDoubles),
							  show(3, kBeautyKind, 2, kKeeps), show(4, kBeautyKind, 2)},
						  base(), d);
	PT_CHECK(t && r.order[0] == 0);
	PT_CHECK(r.doubled[1] && sa::mayShow(r, 2, 3) && !sa::mayShow(r, 3, 4));
	t = sa::playTurn(r, {show(5, kBeautyKind, 0), show(6, kBeautyKind, 1), show(3, kBeautyKind, 2),
						 show(7, kBeautyKind, 2)},
					 base(), d);
	PT_CHECK(t && t->appeal[1] == 20 * 2 + 30 && t->appeal[0] == 20 + 30);

	// Effect 14: the next turn's positions are drawn, r % 4, r % 3, r % 2, r % 1 for entrants 0-3.
	constexpr std::uint32_t kSeed = 0xBEEF;
	sim::Lcg field{kSeed};
	std::vector<std::uint8_t> left{0, 1, 2, 3};
	std::array<std::uint8_t, sc::kEntrants> expected{};
	for (std::uint8_t k = 0; k < sc::kEntrants; ++k) {
		const auto at = field.next() % left.size();
		expected[left[at]] = k;
		left.erase(left.begin() + static_cast<std::ptrdiff_t>(at));
	}
	sc::Draws drawn{kSeed};
	r = sa::Round{.category = 0};
	t = sa::playTurn(r, {show(1, kBeautyKind, 0, kShuffles), show(2, kBeautyKind, 1), show(3, kBeautyKind, 2),
						 show(4, kBeautyKind, 2)},
					 base(), drawn);
	PT_CHECK(t && r.order == expected && drawn.field() == field.state);

	// Effect 23: +30 when no one else's appeal is lower once the share bonus is in: entrant 0, alone on judge 0, has
	// 50 against 1's and 2's 40 and gets nothing; 1 ties 2 for the lowest.
	r = sa::Round{.category = 0};
	t = sa::playTurn(r, {show(1, kBeautyKind, 0, kIfLowest), show(2, kBeautyKind, 1, kIfLowest), show(3, kBeautyKind, 1),
						 show(4, kBeautyKind, 2)},
					 base(), d);
	PT_CHECK(t && t->appeal[0] == 20 + 30 && t->appeal[1] == 20 + 20 + 30);

	// Effect 9: +150 with all four on one judge, where the share bonus is 0.
	r = sa::Round{};
	t = sa::playTurn(r, {show(1, kBeautyKind, 0, kAllOnOne), show(2, kBeautyKind, 0), show(3, kBeautyKind, 0),
						 show(4, kBeautyKind, 0)},
					 base(), d);
	PT_CHECK(t && t->appeal[0] == 20 + 150 && t->appeal[1] == 20);
	// A judge or effect past the tables is refused.
	PT_CHECK(!sa::playTurn(r, {show(5, 0, 3), show(6, 0, 0), show(7, 0, 0), show(8, 0, 0)}, base(), d));
}

// tools/harness/contest_acting.py's contest (Normal, cool): the four turns' choices as the game took them, and what
// it gave. Base points as the effect table has them: effect 1 20, 5 30, 11 0, 13 20, 17 20. The special judge is
// not judge 0 (its bonus there was 50).
void replaysTheGame() {
	sa::BasePoints b{};
	b[1] = 20;
	b[5] = 30;
	b[13] = 20;
	b[17] = 20;
	constexpr std::uint8_t kTough = 4, kCute = 2, kSmart = 3;
	struct Seen {
		std::array<sa::Choice, sc::kEntrants> choices;
		std::array<int, sc::kEntrants> appeal;
		std::array<std::int8_t, sa::kJudges> voltage;
		std::array<std::uint8_t, sc::kEntrants> next;
	};
	const std::array<Seen, sa::kTurns> seen{{
		{{show(33, kTough, 2, 5), show(98, kCoolKind, 0, 1), show(97, kCoolKind, 1, 1), show(209, kCoolKind, 0, 5)},
		 {60, 40, 50, 50}, {20, 10, 0}, {2, 1, 3, 0}},
		{{show(110, kCute, 0, 13), show(84, kCoolKind, 1, 5), show(98, kCoolKind, 0, 1), show(268, kSmart, 2, 11)},
		 {40, 60, 40, 30}, {20, 20, 0}, {2, 3, 0, 1}},
		{{show(33, kTough, 2, 5), show(98, kCoolKind, 0, 1), show(97, kCoolKind, 0, 1), show(209, kCoolKind, 1, 5)},
		 {60, 40, 40, 90}, {40, 30, 0}, {1, 2, 0, 3}},
		{{show(110, kCute, 0, 13), show(85, kCoolKind, 0, 17), show(98, kCoolKind, 0, 1), show(422, kSmart, 1, 5)},
		 {30, 100, 30, 60}, {0, 20, 0}, {1, 2, 0, 3}},
	}};
	sa::Round r{.category = 0, .specialJudge = 2};
	sc::Draws d{0};
	for (std::size_t turn = 0; turn < seen.size(); ++turn) {
		auto t = sa::playTurn(r, seen[turn].choices, b, d);
		PT_CHECK(t && t->appeal == seen[turn].appeal);
		PT_CHECK(r.voltage == seen[turn].voltage);
		if (turn + 1 < seen.size()) {
			PT_CHECK(r.order == seen[turn].next);
		}
	}
	PT_CHECK((r.total == std::array<int, sc::kEntrants>{190, 240, 160, 230}));
}

}  // namespace

int main() {
	replaysTheGame();
	reads();
	plainTurn();
	fullVoltage();
	effects();
	return test::finish("contest_acting_test");
}
