"""Commands 209 and 828, an item's name into a message buffer (game-scripts.md, Commands 209 and 828), from the house
state of script_commands.py: as the mother's 73 starts, her script after it is rewritten to `209 or 828 n item`, then
a cry. The routines they call are watched: the message bank opened (0x0200B144, its third argument), the entry read
(0x0200B1B8, its second) and the buffer written (0x0200B448, its second). Checked, each from a fresh load:
- 209 reads entry `item` of bank 392 into buffer n; 828 reads entry `item` of bank 393; the item may be a variable;
- the cry comes in the command's frame, so neither waits.
About 1 min. usage: run.sh script_names.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

OPEN_BANK, READ_ENTRY, WRITE_BUFFER = 0x0200B144, 0x0200B1B8, 0x0200B448


def named(nds: Nds, patch: bytes, command: int) -> tuple:
    """After `patch` and a cry: the bank opened, the entry read and the buffer written while `command` runs, and the
    frames from it to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, on = [0], [], [False]

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def started(addr, size):
        on[0] = True
        log.append(("start", frame[0]))

    def cried(addr, size):
        on[0] = False
        log.append(("cry", frame[0]))

    def arg(kind, register):
        return lambda a, n: on[0] and log.append((kind, nds.register(register)))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): started, sc.CRY: cried,
             OPEN_BANK: arg("bank", "r2"), READ_ENTRY: arg("entry", "r1"), WRITE_BUFFER: arg("buffer", "r1")}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(30):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if any(k == "cry" for k, _ in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    got = {k: v for k, v in log}
    gap = got["cry"] - got["start"] if {"cry", "start"} <= got.keys() else None
    return got.get("bank"), got.get("entry"), got.get("buffer"), gap


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    got = [named(nds, words(209) + bytes([0]) + words(17), 209), named(nds, words(209) + bytes([3]) + words(1), 209)]
    check("209 reads bank 392's entry for the item into buffer n", got == [(392, 17, 0, 0), (392, 1, 3, 0)], got)
    got = [named(nds, words(828) + bytes([0]) + words(17), 828),
           named(nds, words(40, 0x8005, 2, 828) + bytes([1]) + words(0x8005), 828)]
    check("828 reads bank 393's entry for the item into buffer n", got == [(393, 17, 0, 0), (393, 2, 1, 0)], got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
