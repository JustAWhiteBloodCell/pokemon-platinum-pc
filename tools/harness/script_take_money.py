"""Command 112, money taken by an amount of four bytes (script-commands/100-199.md, Command 112), as script_money.py
runs 113: as the test-bed script's 73 starts, save block 0's money (+ 0x7C) is written, and the script after 73 is
rewritten to `112 N` (N four bytes, never read as a variable) and a cry; the money is read at the cry. Checked, each
from a fresh load:
- N 500 with money 1,000: 500; with money 499: 0 (it stops at 0);
- N 0x4000 (a variable's number if it were read as one) with money 0x5000: 0x1000;
- N 0x12345 with money 0x20000: 0xDCBB (all four bytes count);
- the cry comes in 112's frame.
About 1 min. usage: run.sh script_take_money.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

TAKE = 112
MONEY = 0x0227E1B0 + 0x7C  # save block 0's money (saves.md)


def ran(nds: Nds, money: int, amount: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        nds.write(MONEY, struct.pack("<I", money))
        patch = words(TAKE) + struct.pack("<I", amount) + words(76, 1, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def oncry(addr, size):
        if "cry" not in got:
            got["cry"], got["money"] = frame[0], nds.u32(MONEY)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry, sc.handler(nds, TAKE): lambda a, n: got.setdefault("cmd", frame[0])}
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
    for amount, money, want in ((500, 1000, 500), (500, 499, 0), (0x4000, 0x5000, 0x1000), (0x12345, 0x20000, 0xDCBB)):
        got = ran(nds, money, amount)
        ok = got.get("money") == want and got.get("cry") == got.get("cmd")
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 112 {amount:#x} from {money:#x}: {got} (want {want:#x})", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
