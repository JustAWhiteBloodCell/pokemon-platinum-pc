"""Command 131, a value put in save section 12's list of 200 bytes (script-commands/100-199.md, Command 131), as
script_underground.py runs 133: as the test-bed script's 73 starts, section 12's list at + 0x810 is set for the case and
the script after 73 is rewritten to `131 A B 0x8004` and a cry of 0x8004; the list is read at the cry. Checked, each from
a fresh load:
- `131 5 0 0x8004` as found: 1, and the list's first byte becomes 5;
- with the first 10 bytes used: 1, and byte 10 becomes 5;
- with every byte used but 150: byte 150 takes it;
- with every byte used: 0, and the list does not change;
- A of 0x1234 is cut to its low byte, 0x34; B changes nothing (0 and 0x777 give the same);
- the cry comes in 131's frame.
About 1 min. usage: run.sh script_store_add.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
STORE_AT, STORE_SLOTS = 0x810, 200
ADD = 131


def added(nds: Nds, a: int, b: int, store: bytes | None = None) -> tuple:
    """131's answer, the frames from 131 to the cry, and the list at the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}
    section = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * 12)

    def on73(addr, size):
        if store is not None:
            nds.write(section + STORE_AT, store)
        whole = words(40, 0x8004, 0x77) + words(ADD, a, b, 0x8004) + words(76, 0x8004, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, whole)

    def oncry(addr, size):
        if "cry" not in got:
            got["cry"] = (frame[0], nds.register("r0"))
            got["list"] = nds.read(section + STORE_AT, STORE_SLOTS)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, ADD): lambda a_, n: got.setdefault("start", frame[0]),
             sc.CRY: oncry}
    for at, f in hooks.items():
        nds.hook("exec", at, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for at in hooks:
        nds.hook("exec", at, None)
    if "cry" not in got or "start" not in got:
        return None, None, None
    return got["cry"][1], got["cry"][0] - got["start"], got["list"]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    empty = bytes(STORE_SLOTS)
    answer, frames, got = added(nds, 5, 0, empty)
    check("as found: 1, byte 0", (answer, frames, got) == (1, 0, bytes([5]) + empty[1:]), (answer, frames, got and got[:4]))
    ten = bytes([9] * 10) + bytes(STORE_SLOTS - 10)
    answer, frames, got = added(nds, 5, 0, ten)
    check("10 used: byte 10", (answer, got) == (1, ten[:10] + bytes([5]) + ten[11:]), (answer, got and got[:12]))
    hole = bytes([9] * 150) + b"\0" + bytes([9] * 49)
    answer, frames, got = added(nds, 5, 0, hole)
    check("only 150 free: byte 150", (answer, got) == (1, bytes([9] * 150) + b"\5" + bytes([9] * 49)), (answer, got and got[148:153]))
    full = bytes([9] * STORE_SLOTS)
    answer, frames, got = added(nds, 5, 0, full)
    check("full: 0, unchanged", (answer, got) == (0, full), (answer, got and got[:4]))
    answer, frames, got = added(nds, 0x1234, 0x777, empty)
    check("0x1234: the low byte", (answer, got and got[0]) == (1, 0x34), (answer, got and got[:2]))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
