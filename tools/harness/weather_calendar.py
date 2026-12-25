"""The weather of the zones that follow the calendar (docs/re/field-weather.md, The calendar).

From the test-bed script a warp (190) goes to each of the five zones on set dates, written into the RTC's date cache on
every frame of the warp. Checked: the weather word on arrival is the zone's column of the table's row for the day, in a
year with a 29 February and in one without. Printed: the word where only the save's stored date is changed.
usage: run.sh weather_calendar.py ROM"""
import struct
import sys
from datetime import date
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_period as sp  # noqa: E402
from nds import Nds  # noqa: E402
from script_clock import DATE  # noqa: E402
from script_commands import words  # noqa: E402

TABLE, COLUMNS, WORD = 0x020E98F4, 5, 0x0227F496
ZONES = (371, 373, 383, 340, 165)
CLOCK = 0x10  # of save section 0: whether it runs, then the date, six words on from the start
WARP, END, TILE, WAIT = 190, 2, (8, 8), 700


def row(day: date) -> int:
    """The table has a row for each day of a leap year; without a 29 February, its row is passed over."""
    n = day.timetuple().tm_yday - 1
    leap = date(day.year, 12, 31).timetuple().tm_yday == 366
    return n if leap or day.month <= 2 else n + 1


def written(day: date) -> bytes:
    return struct.pack("<4I", day.year - 2000, day.month, day.day, day.isoweekday() % 7)


def arrived(nds: Nds, zone: int, cache: date | None, stored: date | None) -> int:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    record = sp.SAVE + 0x14 + nds.u32(sp.SAVE + 0x2002C) + CLOCK
    begun = []

    def on73(addr, size):
        if not begun:
            begun.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(WARP, zone, 0, *TILE, 0) + words(END))

    at = sc.handler(nds, 73)
    nds.hook("exec", at, on73)
    nds.hold("a")
    for f in range(WAIT):
        if f == 4:
            nds.hold()
        if begun and cache:
            nds.write(DATE, written(cache))
        if begun and stored:
            nds.write(record + 4, written(stored))
        nds.run(1)
        if nds.u16(WORD) != 0:
            break
    nds.hook("exec", at, None)
    return nds.u16(WORD)


def main() -> int:
    nds, failed = Nds(sys.argv[1], jit=False), 0
    nds.load(str(sc.HOUSE))
    table = nds.read(TABLE, 366 * COLUMNS)

    def line(day):
        return table[row(day) * COLUMNS:][:COLUMNS]

    # For each zone: days whose neighbours in the table differ from them, one after February in each kind of year.
    for column, zone in enumerate(ZONES):
        for year in (2026, 2028):
            days = [date.fromordinal(date(year, 1, 1).toordinal() + n) for n in range(365)]
            edge = [d for a, d in zip(days, days[1:]) if d.month > 2 and line(a)[column] != line(d)[column] != 0]
            for day in edge[:2]:
                got, want = arrived(nds, zone, day, None), line(day)[column]
                failed += got != want
                print(f"{'ok  ' if got == want else 'FAIL'} zone {zone} on {day}: {got}, by the table {want}", flush=True)
            if year == 2026:
                print(f"     zone {zone}, only the save's date {edge[0]}: {arrived(nds, zone, None, edge[0])},"
                      f" by its row {line(edge[0])[column]}, by 1 January {line(days[0])[column]}", flush=True)
    nds.close()
    return failed


if __name__ == "__main__":
    sys.exit(main())
