// The game clock's tick (docs/design/berries.md, The state clock) against tools/harness/berry_clock.py's run: whole
// minutes with the odd seconds lost, nothing under a minute, days across midnight, the clock set back, and a clock not
// yet running.

#include "rom_fixture.h"
#include "sim/clock.h"

using namespace pt;
using test::failures;

namespace {

namespace sc = sim::clock;

void counts() {
	PT_CHECK(sc::dayCount({26, 1, 1, 4, 0, 0, 0}) == 9497);  // the harness's 1 January 2026
	PT_CHECK(sc::dayCount({0, 1, 1, 6, 0, 0, 0}) == 0 && sc::dayCount({0, 3, 1, 3, 0, 0, 0}) == 60);  // 2000 is leap
	PT_CHECK(sc::dayCount({1, 3, 1, 4, 0, 0, 0}) == 366 + 59);
	// The calendar's rows: 1 March has the same one in 2026 and in 2028, a leap year, and 31 December the last.
	PT_CHECK(sc::calendarRow({26, 1, 1}) == 0 && sc::calendarRow({26, 2, 28}) == 58 && sc::calendarRow({28, 2, 29}) == 59);
	PT_CHECK(sc::calendarRow({26, 3, 1}) == 60 && sc::calendarRow({28, 3, 1}) == 60);
	PT_CHECK(sc::calendarRow({26, 12, 31}) == sc::kCalendarRows - 1 && sc::calendarRow({28, 12, 31}) == sc::kCalendarRows - 1);
	PT_CHECK(sc::seconds({0, 1, 2, 0, 1, 2, 3}) == 86400 + 3723);
	for (const sc::Moment m : {sc::Moment{26, 1, 1, 4, 12, 0, 0}, sc::Moment{24, 2, 29, 4, 23, 59, 59},
							   sc::Moment{0, 1, 1, 6, 0, 0, 0}, sc::Moment{99, 12, 31, 4, 1, 2, 3}}) {
		PT_CHECK(sc::fromSeconds(sc::seconds(m)) == m);  // each with its own weekday
	}
	PT_CHECK((sc::after({26, 1, 1, 0, 23, 59, 30}, 45) == sc::Moment{26, 1, 2, 5, 0, 0, 15}));
	PT_CHECK(sc::frameSeconds(59) == 0 && sc::frameSeconds(60) == 1 && sc::frameSeconds(59826) == 999);
}

void ticks() {
	sc::Stored s{true, {26, 1, 1, 4, 12, 0, 0}, 9497};
	PT_CHECK((sc::tick(s, {26, 1, 1, 4, 12, 2, 30}) == sc::Passed{0, 2}) && s.last.second == 30);
	PT_CHECK((sc::tick(s, {26, 1, 1, 4, 12, 3, 20}) == sc::Passed{0, 0}) && s.last.minute == 2);
	s.last = {26, 1, 1, 4, 23, 59, 10};
	PT_CHECK((sc::tick(s, {26, 1, 2, 5, 0, 5, 30}) == sc::Passed{1, 6}) && s.days == 9498 && s.last.day == 2);
	PT_CHECK((sc::tick(s, {26, 1, 1, 4, 22, 5, 30}) == sc::Passed{0, 0}) && s.days == 9497 && s.last.hour == 22);
	PT_CHECK((sc::tick(s, {26, 1, 4, 0, 22, 5, 30}) == sc::Passed{3, 3 * 1440}) && s.days == 9500);
	sc::Stored off{};
	const sc::Stored before = off;
	PT_CHECK((sc::tick(off, {26, 1, 4, 0, 22, 5, 30}) == sc::Passed{}) && off == before);
}

}  // namespace

int main() {
	counts();
	ticks();
	return test::finish("clock_test");
}
