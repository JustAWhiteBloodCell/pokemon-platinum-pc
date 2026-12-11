"""Commands 209 and 828, an item's name into a message buffer (script-commands/200-299.md, Commands 209 and 828), from the house
state of script_commands.py: as the test-bed script's 73 starts, the test-bed script after it is rewritten to `209 or 828 n item`, then
a cry. The routines they call are watched: the message bank opened (0x0200B144, its third argument), the entry read
(0x0200B1B8, its second) and the buffer written (0x0200B448, its second). Checked, each from a fresh load:
- 209 reads entry `item` of bank 392 into buffer n; 828 reads entry `item` of bank 393; the item may be a variable;
- 211 reads the move a TM or HM teaches from bank 647 (the moves' names) into buffer n: the move from the ARM9's table
  at 0x020F0BFC (a halfword per item from 328), 0 for another item, 1 with the table's first halfword set to 1;
- 210 reads entry v of bank 396 (the bag pockets' names), v a number or a variable that 128 set from an item;
- the cry comes in the command's frame, so none of them waits.
About 1 min. usage: run.sh script_names.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

OPEN_BANK, READ_ENTRY, WRITE_BUFFER = 0x0200B144, 0x0200B1B8, 0x0200B448


def named(nds: Nds, patch: bytes, command: int, before=None) -> tuple:
    """After `patch` and a cry: the bank opened, the entry read and the buffer written while `command` runs, and the
    frames from it to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, on = [0], [], [False]

    def on73(addr, size):
        if before:
            before(nds)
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
    moves = [named(nds, words(211) + bytes([0]) + words(i), 211) for i in (328, 329, 420, 427, 17)]
    moves.append(named(nds, words(211) + bytes([2]) + words(328), 211, lambda n: n.w16(0x020F0BFC, 1)))
    check("211 reads bank 647's entry for the TM's move into buffer n",
          moves == [(647, 264, 0, 0), (647, 337, 0, 0), (647, 15, 0, 0), (647, 431, 0, 0), (647, 0, 0, 0),
                    (647, 1, 2, 0)], moves)
    pockets = [named(nds, words(210) + bytes([0]) + words(3), 210),
               named(nds, words(128, 17, 0x8005, 210) + bytes([2]) + words(0x8005), 210)]
    check("210 reads bank 396's entry for the pocket into buffer n", pockets == [(396, 3, 0, 0), (396, 1, 2, 0)],
          pockets)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
