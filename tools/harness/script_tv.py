#!/usr/bin/env python3
"""Command 565, the TV set (script-commands/500-599.md, Command 565), from the house state of script_commands.py with
the clock record (block 0 + 0x10, as berry_clock.py writes it) set as each case says once the player stands by her
and the RTC fixed to the same time. The programme comes from the record, the time the field last ticked on (with the
RTC fixed alone, each case gave the one before's programme, the script holding the tick); the greeting's line from
the live RTC's hour (with the record alone, it was 1 in every case: the harness's RTC said 12:00): the test-bed script after 73 is rewritten
to 565 mode 1 with K 0 into variables 0x4010 and 0x4011, 565 mode 0 into 0x4012, then 2, and the variables are read.
arc/tv.narc member 0 is the timetable: 96 rows of 7 bytes, row = quarter + 4 x ((hour + 19) mod 24), column =
(weekday + 6) mod 7 with weekday 0 Sunday; each byte a programme, 1 to 9. Checked, in each case:
a. 0x4010 is 622 and 0x4011 is 7 x (the timetable's programme - 1) + the greeting line, 0 for hours 4-9, 1 for 10-16,
   2 for the rest;
b. mode 0 on a fresh slot gives 2 (no item shown yet);
c. at Sunday 04:50 (programme 5, group 2, whose records the house state lacks) mode 6 gives 0 and draws nothing from
   the main MT (0x0201D35C), and mode 4 draws once and gives bank 623.
About 2 min. usage: run.sh script_tv.py ROM
"""
import datetime
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import berry_clock as bc  # noqa: E402
import script_commands as sc  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import Nds  # noqa: E402

TV_SET, END = 565, 2
BANK, LINE, STATE = 0x4010, 0x4011, 0x4012
TIMETABLE, ROW_BYTES, LINES_PER_PROGRAMME = 0, 7, 7
NOTHING_SHOWN, GREETING_BANK = 2, 622
MT_DRAW = 0x0201D35C
CHOOSE, FILLER, FILLER_BANK = 6, 4, 623
NO_RECORDS = datetime.datetime(2026, 1, 4, 4, 50)
RTC_SETTLE = 60  # frames for the RTC fixed to reach the game's copy of it
# Monday 05:00 (row 0, column 0), Sunday 04:45 (the last row), and a Wednesday afternoon and evening.
CASES = (datetime.datetime(2026, 1, 5, 5, 0), datetime.datetime(2026, 1, 4, 4, 50),
         datetime.datetime(2026, 1, 7, 13, 20), datetime.datetime(2026, 1, 7, 21, 35))


def greeting(hour: int) -> int:
    return 0 if 4 <= hour <= 9 else 1 if 10 <= hour <= 16 else 2


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    tv = next(i for i, name in rom.names.items() if name == "arc/tv.narc")
    table = Narc(rom.file(tv)).member(TIMETABLE)
    n = Nds(sys.argv[1], jit=False)
    failed = 0
    for t in CASES:
        def fix(nds: Nds, t=t) -> None:
            bc.write(nds, t)  # the record the field ticks on: the programme is read from it
            nds.lib.desmume_harness_fix_rtc(t.year, t.month, t.day, t.hour, t.minute, t.second)  # the greeting's hour
            nds.run(RTC_SETTLE)
            bc.write(nds, t)
        sc.patched(n, sc.words(TV_SET, 1, 0, BANK, LINE, TV_SET, 0, STATE, END), before=fix)
        bank, line, state = (n.u16(sc.variable(v)) for v in (BANK, LINE, STATE))
        weekday = (t.weekday() + 1) % 7
        row = t.minute // 15 + 4 * ((t.hour + 19) % 24)
        programme = table[row * ROW_BYTES + (weekday + 6) % 7]
        want = LINES_PER_PROGRAMME * (programme - 1) + greeting(t.hour)
        a = bank == GREETING_BANK and line == want
        b = state == NOTHING_SHOWN
        failed += (not a) + (not b)
        print(f"{'ok  ' if a else 'FAIL'} a. {t:%a %H:%M}: bank {bank}, line {line} (programme {programme}, want {want})",
              flush=True)
        print(f"{'ok  ' if b else 'FAIL'} b. {t:%a %H:%M}: mode 0 gives {state}", flush=True)
    for mode, patch, want_draws in ((CHOOSE, sc.words(TV_SET, CHOOSE, BANK, END), 0),
                                    (FILLER, sc.words(TV_SET, FILLER, BANK, LINE, END), 1)):
        draws = []

        def fix_draws(nds: Nds, t=NO_RECORDS) -> None:
            bc.write(nds, t)
            nds.lib.desmume_harness_fix_rtc(t.year, t.month, t.day, t.hour, t.minute, t.second)
            nds.run(RTC_SETTLE)
            bc.write(nds, t)
            nds.write(sc.variable(BANK), b"\xff\xff")
            nds.hook("exec", MT_DRAW, lambda a, k: draws.append(1))

        sc.patched(n, patch, before=fix_draws)
        n.hook("exec", MT_DRAW, None)
        got = n.u16(sc.variable(BANK))
        c = len(draws) == want_draws and got == (0 if mode == CHOOSE else FILLER_BANK)
        failed += not c
        print(f"{'ok  ' if c else 'FAIL'} c. mode {mode}: {len(draws)} MT draws, 0x4010 {got}", flush=True)
    n.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
