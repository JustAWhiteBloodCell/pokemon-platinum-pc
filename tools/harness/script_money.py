"""Command 113, whether the player has at least an amount of money (script-commands/100-199.md, Command 113), from
the house
state of script_commands.py: as the test-bed script's 73 starts, save block 0's money (+ 0x7C) is written, and the
script after 73 is rewritten to `113 0x800C N` (N four bytes), a cry of 0x800C and 2; the cry's species is the answer.
Checked, each from a fresh load:
- N 500 with money 499, 500 and 501: 0, 1 and 1;
- N 0x4000 (which would name a variable if it were read as one) with money 0x3FFF and 0x4000: 0 and 1;
- N 0x10000 with money 0xFFFF and 0x10000: 0 and 1 (all four bytes count);
- each answer comes in the command's frame.
About 1 min. usage: run.sh script_money.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

HAS_MONEY = 113
MONEY = 0x0227E1B0 + 0x7C  # save block 0's money (saves.md)
ANSWER = 0x800C


def ran(nds: Nds, money: int, amount: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        nds.write(MONEY, struct.pack("<I", money))
        patch = words(HAS_MONEY, ANSWER) + struct.pack("<I", amount) + words(76, ANSWER, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.register("r0"))),
             sc.handler(nds, HAS_MONEY): lambda a, n: got.setdefault("cmd", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(12):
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
    for amount, cases in ((500, ((499, 0), (500, 1), (501, 1))), (0x4000, ((0x3FFF, 0), (0x4000, 1))),
                          (0x10000, ((0xFFFF, 0), (0x10000, 1)))):
        for money, want in cases:
            got = ran(nds, money, amount)
            cry = got.get("cry", (None, None))
            ok = cry[1] == want and cry[0] == got.get("cmd")
            failed += not ok
            print(f"{'ok  ' if ok else 'FAIL'} 113 {amount:#x} with money {money:#x}: {got} (want {want})", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
