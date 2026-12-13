"""The game clock's tick (docs/design/berries.md, The clock), from the house state of script_commands.py, in the field. The clock
record is block 0 + 0x10: a u32 set to 1 once the clock runs, the last reading's year - 2000, month, day, weekday,
hour, minute and second as u32 at + 4 to + 0x1C, and the day count since 1 January 2000 at + 0x20. Berry patch 0
(block 0 + 0x20C4) is made active at stage 1 with 100 minutes left, so the minutes a tick passes show as its minutes
left falling. The harness's RTC is the time last fixed plus the frames run since power-on, so each case first writes a
reading far ahead, which the next tick replaces with now. Checked, in one run:
- 150 s on: 2 minutes pass (100 to 98 left) and the record holds now to the second (its odd 30 s are lost);
- 20 s more: nothing passes and the record is kept;
- a tick at 23:59 stores it; then the RTC at 00:05:30: the day count and date move to the new day, flags 0xAA0 and
  0xB5F clear and 0xB60 not, and 6 minutes pass (100 to 94 left): minutes count across midnight. The minute step
  compares with its own copy of the last reading: a reading written into the record alone moves the day step, not
  the minutes;
- the RTC set 2 hours back: nothing passes, the record holds the earlier time and day.
About 1 min. usage: run.sh berry_clock.py ROM
"""
import datetime
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import DEFAULT_RTC, ROOT, Nds  # noqa: E402

CLOCK, PATCH = 0x0227E1B0 + 0x10, 0x0227E1B0 + 0x20C4
FLAGS = sc.BLOCK + 0x240
DAILY_FIRST, DAILY_LAST = 0xAA0, 0xB5F
FIELD_SECOND = 60
EPOCH = datetime.datetime(2000, 1, 1)


def record(nds: Nds) -> tuple:
    return struct.unpack("<9I", nds.read(CLOCK, 36))


def when(r: tuple) -> datetime.datetime:
    return datetime.datetime(2000 + r[1], r[2], r[3], r[5], r[6], r[7])


def write(nds: Nds, t: datetime.datetime) -> None:
    weekday = (t.weekday() + 1) % 7  # 0 Sunday
    nds.write(CLOCK, struct.pack("<9I", 1, t.year - 2000, t.month, t.day, weekday, t.hour, t.minute, t.second,
                                 (t - EPOCH).days))


def left(nds: Nds) -> int:
    return struct.unpack_from("<H", nds.read(PATCH, 4), 2)[0]


def flag(nds: Nds, f: int) -> bool:
    return bool(nds.read(FLAGS + f // 8, 1)[0] >> f % 8 & 1)


def set_flag(nds: Nds, f: int) -> None:
    b = nds.read(FLAGS + f // 8, 1)[0]
    nds.write(FLAGS + f // 8, bytes([b | 1 << f % 8]))


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    fixed = datetime.datetime(*DEFAULT_RTC)

    def fix(t: datetime.datetime) -> None:
        nds.lib.desmume_harness_fix_rtc(t.year, t.month, t.day, t.hour, t.minute, t.second)

    def sync() -> datetime.timedelta:
        """Now, by a far reading the tick replaces; returns the RTC's lead over the time fixed."""
        write(nds, datetime.datetime(2099, 1, 1))
        nds.run(2)
        return when(record(nds)) - fixed

    offset = sync()
    now = fixed + offset
    nds.write(PATCH, bytes([1, 1]) + struct.pack("<HHHH", 100, 0, 0, 0) + bytes([100, 5, 0, 1]))
    fix(fixed + datetime.timedelta(seconds=150))
    nds.run(FIELD_SECOND)
    r = record(nds)
    target = now + datetime.timedelta(seconds=150)
    check("150 s on: 2 minutes pass, now stored to the second",
          left(nds) == 98 and abs((when(r) - target).total_seconds()) <= 2, (left(nds), when(r), target))
    kept = record(nds)
    fix(fixed + datetime.timedelta(seconds=170))
    nds.run(FIELD_SECOND)
    check("20 s more: nothing passes", left(nds) == 98 and record(nds) == kept, (left(nds), record(nds)))

    day = datetime.datetime(2026, 1, 1)
    fix(day + datetime.timedelta(hours=23, minutes=59) - offset)
    nds.run(FIELD_SECOND)
    r = record(nds)
    check("a tick at 23:59 stores it", (r[5], r[6]) == (23, 59), r)
    nds.write(PATCH, bytes([1, 1]) + struct.pack("<HHHH", 100, 0, 0, 0) + bytes([100, 5, 0, 1]))
    for f in (DAILY_FIRST, DAILY_LAST, DAILY_LAST + 1):
        set_flag(nds, f)
    fix(day + datetime.timedelta(days=1, minutes=5, seconds=30) - offset)
    nds.run(FIELD_SECOND)
    r = record(nds)
    check("past midnight: the new day's count and date", r[8] == 9498 and r[1:5] == (26, 1, 2, 5), r)
    check("past midnight: flags 0xAA0 and 0xB5F clear, 0xB60 not",
          not flag(nds, DAILY_FIRST) and not flag(nds, DAILY_LAST) and flag(nds, DAILY_LAST + 1),
          [flag(nds, f) for f in (DAILY_FIRST, DAILY_LAST, DAILY_LAST + 1)])
    check("past midnight: 6 minutes pass, now stored", left(nds) == 94 and (r[5], r[6]) == (0, 5), (left(nds), r))

    before = record(nds)
    fix(day + datetime.timedelta(days=1, minutes=5, seconds=30) - offset - datetime.timedelta(hours=2))
    nds.run(FIELD_SECOND)
    r = record(nds)
    kept = left(nds)
    check("2 hours back: nothing passes, the earlier time and day stored",
          left(nds) == kept and r[8] == 9497 and (r[3], r[5], r[6]) == (1, 22, 5), (before, r))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
