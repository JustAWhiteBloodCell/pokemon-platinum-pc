// The contest's stage (docs/design/contest.md): the Visual round's values and score, the results' totals and places,
// and the stage's draws. The numbers are worked by hand from the rules.
#include <cstdint>
#include <vector>

#include "rom_fixture.h"
#include "sim/contest.h"

using namespace pt;
using test::failures;

namespace {

namespace sc = sim::contest;

constexpr std::uint8_t kCool = 0, kCute = 2;
constexpr std::uint8_t kNormal = 0, kGreat = 1, kMaster = 3;
constexpr std::uint16_t kCoolScarf = 260, kBeautyScarf = 261, kCuteScarf = 262;

void rounds() {
	PT_CHECK(sc::hasRound(0, sc::Round::Visual) && sc::hasRound(0, sc::Round::Acting) &&
			 !sc::hasRound(0, sc::Round::Dance));
	PT_CHECK(sc::hasRound(1, sc::Round::Dance) && !sc::hasRound(1, sc::Round::Acting));
	PT_CHECK(sc::hasRound(2, sc::Round::Visual) && sc::hasRound(2, sc::Round::Dance) &&
			 sc::hasRound(2, sc::Round::Acting));
	PT_CHECK(sc::hasRound(3, sc::Round::Visual) && !sc::hasRound(3, sc::Round::Dance));
	PT_CHECK(sc::hasRound(5, sc::Round::Dance) && sc::hasRound(7, sc::Round::Acting) &&
			 !sc::hasRound(7, sc::Round::Visual));
	PT_CHECK(!sc::hasRound(9, sc::Round::Visual));
}

void condition() {
	// Cool 50 with tough 40, beauty 20 and sheen 6 beside it: 50 + 66 / 2.
	sc::Condition c{.stats = {50, 20, 10, 30, 40}, .sheen = 6, .heldItem = 0};
	PT_CHECK(sc::conditionValue(c, kCool) == 83);
	c.heldItem = kCoolScarf;
	PT_CHECK(sc::conditionValue(c, kCool) == 91);
	c.heldItem = kBeautyScarf;
	PT_CHECK(sc::conditionValue(c, kCool) == 87);
	c.heldItem = kCuteScarf;
	PT_CHECK(sc::conditionValue(c, kCool) == 83);
	// Cute 10 with beauty 20, smart 30 and sheen 6: 10 + 56 / 2, its own scarf held.
	PT_CHECK(sc::conditionValue(c, kCute) == 41);
}

void dressUp() {
	std::vector<std::uint8_t> member(sc::kAccessories);
	member[3] = 4;
	member[99] = 7;
	auto theme = sc::readThemePoints(member);
	PT_CHECK(theme.has_value());
	PT_CHECK(!sc::readThemePoints(std::vector<std::uint8_t>(sc::kAccessories - 1)));
	const std::vector<std::uint8_t> worn{3, 99, 3, 0};
	PT_CHECK(sc::dressUpValue(*theme, worn) == 15);
	PT_CHECK(sc::dressUpValue(*theme, {}) == 0);
	PT_CHECK(!sc::dressUpValue(*theme, std::vector<std::uint8_t>{100}));
	PT_CHECK(!sc::dressUpValue(*theme, std::vector<std::uint8_t>(sc::kWornAtMost + 1)));
}

void visual() {
	PT_CHECK(sc::visualScore(kNormal, 83, 0) == 8);
	PT_CHECK(sc::visualScore(kNormal, 9, 0) == 0);
	PT_CHECK(sc::visualScore(kNormal, 10, 3) == 2);  // 10 reached; dress-up 3 is not past 3
	PT_CHECK(sc::visualScore(kNormal, 10, 5) == 3);
	PT_CHECK(sc::visualScore(kGreat, 91, 10) == 3);
	PT_CHECK(sc::visualScore(kMaster, 600, 31) == 12);
	PT_CHECK(sc::visualScore(sc::kLinkRank, 450, 11) == 7);
}

void totalsAndPlaces() {
	sc::Scores s{};
	s[static_cast<std::size_t>(sc::Round::Visual)] = {12, 6, 3, 0};
	s[static_cast<std::size_t>(sc::Round::Acting)] = {10, 20, 5, 0};
	s[static_cast<std::size_t>(sc::Round::Dance)] = {99, 0, 0, 0};  // not in mode 0
	// Visual is 115 points and Acting 77: 115 + 38, 57 + 77, 28 + 19.
	PT_CHECK((sc::totals(0, s) == std::array<int, sc::kEntrants>{153, 134, 47, 0}));
	// A third each: Visual's points 33, 17, 8 are 100%, 51% and 24% of 64; Dance's 33 is 64; Acting's 17, 33, 8.
	PT_CHECK((sc::totals(2, s) == std::array<int, sc::kEntrants>{160, 96, 30, 0}));
	PT_CHECK((sc::totals(3, s) == std::array<int, sc::kEntrants>{192, 96, 48, 0}));
	s[static_cast<std::size_t>(sc::Round::Dance)] = {0, 0, 0, 0};
	PT_CHECK((sc::totals(5, s) == std::array<int, sc::kEntrants>{0, 0, 0, 0}));
	// tools/harness/contest_stage.py's contest: Acting 210, 220, 150, 190 are 38, 40, 27, 34 points (4000 / 220 =
	// 18), so 95%, 100%, 67% and 85%, not 100 × s / best.
	s[static_cast<std::size_t>(sc::Round::Visual)] = {0, 4, 4, 4};
	s[static_cast<std::size_t>(sc::Round::Acting)] = {210, 220, 150, 190};
	PT_CHECK((sc::totals(0, s) == std::array<int, sc::kEntrants>{73, 192, 166, 180}));
	s[static_cast<std::size_t>(sc::Round::Acting)] = {210, 230, 150, 190};
	PT_CHECK((sc::totals(0, s) == std::array<int, sc::kEntrants>{70, 192, 165, 178}));

	PT_CHECK((sc::places({153, 134, 47, 0}, {0, 0, 0, 0}) == std::array<std::uint8_t, sc::kEntrants>{0, 1, 2, 3}));
	PT_CHECK((sc::places({10, 20, 20, 5}, {0, 1, 9, 0}) == std::array<std::uint8_t, sc::kEntrants>{2, 1, 0, 3}));
	PT_CHECK((sc::places({5, 5, 5, 5}, {3, 3, 3, 3}) == std::array<std::uint8_t, sc::kEntrants>{0, 1, 2, 3}));
}

void draws() {
	constexpr std::uint32_t kSeed = 0x1234;
	sim::Lcg field{kSeed};
	sc::Draws d{kSeed};
	const auto ties = d.ties();
	for (const std::uint16_t t : ties) {
		PT_CHECK(t == field.next());
	}
	PT_CHECK(d.field() == field.state);
}

}  // namespace

int main() {
	rounds();
	condition();
	dressUp();
	visual();
	totalsAndPlaces();
	draws();
	return test::finish("contest_test");
}
