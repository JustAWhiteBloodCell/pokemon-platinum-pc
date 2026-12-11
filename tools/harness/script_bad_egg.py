"""Command 695 (script-commands/600-699.md, Command 695), from the house state of script_commands.py: as the test-bed script's 73
starts, the script after 73 is rewritten to gifts (150) of Turtwig and Piplup, `695 0x800C` and a cry of 0x800C plus
1. As 695 starts, the second member may get the egg bit (section B + 0x10, bit 30, its checksum made again), a broken
checksum (the word at + 6 plus 1), or bit 2 of its word at + 4. Checked, each from a fresh load:
- with none of them, or the egg bit alone, 695 gives 0, and the cry comes 2 or 3 frames after 695;
- with the checksum broken or bit 2 set, egg or not, it gives 1, and the cry comes in 695's frame.
The explainer named the routine; the frames the scan takes are its CPU time (it scans the party 80 times). About 1 min.
usage: run.sh script_bad_egg.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402
from script_event_member import EGG_BIT, EGG_HALF, mark  # noqa: E402

GIVE, BAD_EGG, CRY = 150, 695, 76
TURTWIG, PIPLUP = 387, 390
SLOT = 1


def egg(nds: Nds) -> None:
    mark(nds, SLOT, EGG_HALF, EGG_BIT)


def broken(nds: Nds) -> None:
    at = bt.PARTY + bt.ENTRY * SLOT + 6
    nds.write(at, struct.pack("<H", (nds.u16(at) + 1) & 0xFFFF))


def flagged(nds: Nds) -> None:
    at = bt.PARTY + bt.ENTRY * SLOT + 4
    nds.write(at, struct.pack("<H", nds.u16(at) | 4))


def ran(nds: Nds, changes=()) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(addr, size):
        gifts = b"".join(words(GIVE, s, 5, 0, 0x800D) for s in (TURTWIG, PIPLUP))
        nds.write(nds.u32(nds.register("r0") + 8) + 2,
                  gifts + words(40, 0x800C, 7, BAD_EGG, 0x800C, 38, 0x800C, 1, CRY, 0x800C, 0, 2))

    def on695(addr, size):
        got["at"] = frame[0]
        for change in changes:
            change(nds)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, BAD_EGG): on695,
             sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.register("r0") - 1))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(20):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return (got["cry"][1], got["cry"][0] - got["at"]) if "cry" in got and "at" in got else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for name, changes, want in [("none", (), 0), ("egg", (egg,), 0), ("egg, broken", (egg, broken), 1),
                                ("broken", (broken,), 1), ("egg, flagged", (egg, flagged), 1),
                                ("flagged", (flagged,), 1)]:
        got = ran(nds, changes)
        ok = got is not None and got[0] == want and (got[1] == 0 if want else got[1] in (2, 3))
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
