"""Commands 564 and 616, the clock's weekday and hour (script-commands/500-599.md, Commands 564 and 616), from the
test-bed script
(script_commands.patched): 564 into 0x4080, 616 into 0x4081 and 438 into 0x4082. Checked, each from a fresh load:
- as found (the harness clock, 2026-01-01, a Thursday, at 12): 564 gives 4, the word at +0xC of the RTC's date cache
  (RAM 0x021BF5D8), and 616 gives 12;
- that word written to 5 as 73 starts: 564 gives 5;
- the hour of save section 0 (+0x24, as script_period.py writes it) written to 3 and 20: 616 gives 3 and 20, and 438
  the periods 4 and 3 of the same hour.
About 1 min. usage: run.sh script_clock.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_period as sp  # noqa: E402
from nds import Nds  # noqa: E402

DATE = 0x021BF5D8
WEEKDAY = DATE + 0xC


def answers(n: Nds, weekday=None, hour=None) -> list[int]:
    def before(m):
        if weekday is not None:
            m.write(WEEKDAY, struct.pack("<I", weekday))
        if hour is not None:
            m.w32(sp.SAVE + 0x14 + m.u32(sp.SAVE + 0x2002C) + 0x24, hour)

    sc.patched(n, sc.words(564, 0x4080, 616, 0x4081, 438, 0x4082, 2), before=before)
    return [n.u16(sc.variable(v)) for v in (0x4080, 0x4081, 0x4082)]


def main() -> int:
    n = Nds(sys.argv[1], jit=False)
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    got = answers(n)
    check("as found: Thursday 4, hour 12", got[:2] == [4, 12], got)
    got = answers(n, weekday=5)
    check("weekday 5", got[0] == 5, got)
    for hour, period in ((3, 4), (20, 3)):
        got = answers(n, hour=hour)
        check(f"hour {hour}", got[1:] == [hour, period], got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
