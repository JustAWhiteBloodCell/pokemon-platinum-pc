"""Commands 125 and 126, the bag's tests (game-scripts.md, Commands 125 and 126), from the house state of
script_commands.py: as the mother's 73 starts, the bag (block 0 + 0x630, saves.md, The bag) is written and her script
after 73 rewritten to `125 or 126 item n 0x8004`, then a cry of 0x8004. Checked, each from a fresh load:
- 126 gives 1 when the first slot holding the item in the item's own pocket has n or more, else 0 (an absent item
  gives 0 for n = 0 too; the item in another pocket is not seen);
- 125 gives 1 when n more fit: in the first slot holding the item, up to 999 (99 in the TMs' pocket); with no slot
  holding it, in a free slot of its pocket, with no limit on n;
- item and n may be variables;
- the cry comes in 125's or 126's frame, so neither waits.
About 3 min. usage: run.sh script_bag.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BAG = 0x0227E1B0 + 0x630
ITEMS, MEDICINE, MACHINES = 0x000, 0x51C, 0x35C
POTION, TM01 = 17, 328


def asked(nds: Nds, patch: bytes, slots: list[tuple[int, int, int]]) -> tuple[int | None, int | None]:
    """The cry's argument after `patch` with the bag holding `slots` (offset, item, count), and the frames from the
    125 or 126 to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        nds.write(BAG, bytes(0x770))
        for off, item, count in slots:
            nds.write(BAG + off, struct.pack("<HH", item, count))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 0x8004, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: log.append(("cry", frame[0], nds.register("r0")))}
    for c in (125, 126):
        hooks[sc.handler(nds, c)] = lambda a, n: log.append(("test", frame[0], 0))
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if any(e[0] == "cry" for e in log):
            break
    for a in hooks:
        nds.hook("exec", a, None)
    test = next((e[1] for e in log if e[0] == "test"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    return (cry[2], cry[1] - test) if cry and test is not None else (None, None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    def answers(cases):
        got = [asked(nds, words(*c), s) for c, s in cases]
        return [a for a, _ in got], {g for _, g in got}

    has = [((126, POTION, 5, 0x8004), [(MEDICINE, POTION, 5)]),
           ((126, POTION, 6, 0x8004), [(MEDICINE, POTION, 5)]),
           ((126, POTION, 5, 0x8004), [(MEDICINE, POTION, 3), (MEDICINE + 4, POTION, 10)]),
           ((126, POTION, 1, 0x8004), []),
           ((126, POTION, 0, 0x8004), []),
           ((126, POTION, 5, 0x8004), [(ITEMS, POTION, 5)])]
    got, gaps = answers(has)
    check("126 tests the first slot of the item's pocket", got == [1, 0, 0, 0, 0, 0], got)
    fits = [((125, POTION, 1, 0x8004), [(MEDICINE, POTION, 998)]),
            ((125, POTION, 2, 0x8004), [(MEDICINE, POTION, 998)]),
            ((125, POTION, 1, 0x8004), [(MEDICINE, POTION, 999), (MEDICINE + 4, POTION, 5)]),
            ((125, TM01, 1, 0x8004), [(MACHINES, TM01, 98)]),
            ((125, TM01, 2, 0x8004), [(MACHINES, TM01, 98)]),
            ((125, POTION, 1, 0x8004), [(MEDICINE + 4 * i, 18 + i, 1) for i in range(40)]),
            ((125, POTION, 1, 0x8004), [(MEDICINE + 4 * i, 18 + i, 1) for i in range(39)]),
            ((125, POTION, 1000, 0x8004), []),
            ((125, TM01, 100, 0x8004), [])]
    got, more = answers(fits)
    check("125 tests room: 999, 99 for TMs, a free slot with no limit", got == [1, 0, 0, 1, 0, 0, 1, 1, 1], got)
    through = [((40, 0x8005, POTION, 40, 0x8006, 5, 126, 0x8005, 0x8006, 0x8004), [(MEDICINE, POTION, 5)]),
               ((40, 0x8005, POTION, 40, 0x8006, 2, 125, 0x8005, 0x8006, 0x8004), [(MEDICINE, POTION, 998)])]
    got, _ = answers(through)
    check("item and n through variables", got == [1, 0], got)
    gaps |= more
    check("the cry comes in the test's frame", gaps == {0}, gaps)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
