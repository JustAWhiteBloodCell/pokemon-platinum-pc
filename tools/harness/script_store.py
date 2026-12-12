"""Commands 427, 419 and 820, the Veilstone Store's money and record commands (script-commands/400-499.md, Commands
419 and 427; 800-899.md, Command 820), from the house state of script_commands.py: as the test-bed script's 73
starts, save block 0's money (+ 0x7C) and a record (as script_records.py sets one) may be written, and the script
after 73 is rewritten to `40 0x8005 V`, the case's command, a cry of 0x800C and 2. The money and the record are read
as the cry comes. Checked, each from a fresh load:
- `427 0x800C 500` with money 499 and 500: 0 and 1; `427 0x800C 0x8005` with 0x8005 500 and money 499 and 500: 0 and
  1 (the amount is a value);
- `419 300` with money 1,000: 700; with money 100: 0; `419 0x8005` with 0x8005 300 and money 1,000: 700;
- `820 0x23 0x8005` with 0x8005 7, record 0x23 from 5: 12; from 999,999,995: 999,999,999; `820 0x73 100` from 9,950:
  9,999;
- each case's cry comes in its command's frame.
The explainer named the routines. About 2 min. usage: run.sh script_store.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import card_picture as cp  # noqa: E402
import script_commands as sc  # noqa: E402
import script_records as sr  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

TAKE, HAS, ADD = 419, 427, 820
MONEY = 0x0227E1B0 + 0x7C  # save block 0's money (saves.md)
ANSWER, VALUE = 0x800C, 0x8005


def ran(nds: Nds, command: list[int], money: int, value: int = 0, rid: int | None = None,
        start: int | None = None) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        nds.write(MONEY, struct.pack("<I", money))
        if rid is not None and start is not None:
            cp.set_record(nds, rid, start)
        patch = words(40, VALUE, value) + words(*command) + words(76, ANSWER, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def oncry(addr, size):
        if "cry" not in got:
            got["cry"] = (frame[0], nds.register("r0"))
            got["money"] = nds.u32(MONEY)
            got["record"] = sr.record(nds, rid) if rid is not None else None

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry,
             sc.handler(nds, command[0]): lambda a, n: got.setdefault("cmd", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(10):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    def same_frame(g):
        return "cry" in g and g["cry"][0] == g.get("cmd")

    for money, answer in ((499, 0), (500, 1)):
        g = ran(nds, [HAS, ANSWER, 500], money)
        check(f"427 500 with money {money}: {answer}", same_frame(g) and g["cry"][1] == answer, g)
        g = ran(nds, [HAS, ANSWER, VALUE], money, value=500)
        check(f"427 0x8005 (500) with money {money}: {answer}", same_frame(g) and g["cry"][1] == answer, g)
    for command, value, money, left in (([TAKE, 300], 0, 1000, 700), ([TAKE, 300], 0, 100, 0),
                                        ([TAKE, VALUE], 300, 1000, 700)):
        g = ran(nds, command, money, value=value)
        check(f"419 {command[1]:#x} with money {money}: {left}", same_frame(g) and g["money"] == left, g)
    for command, value, rid, start, end in (([ADD, 0x23, VALUE], 7, 0x23, 5, 12),
                                            ([ADD, 0x23, VALUE], 7, 0x23, 999_999_995, 999_999_999),
                                            ([ADD, 0x73, 100], 0, 0x73, 9_950, 9_999)):
        g = ran(nds, command, 0, value=value, rid=rid, start=start)
        check(f"820 {rid:#x} from {start}: {end}", same_frame(g) and g["record"] == end, g)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
