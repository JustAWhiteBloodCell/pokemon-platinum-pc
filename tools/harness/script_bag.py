"""Commands 125 and 126, the bag's tests (script-commands/100-199.md, Commands 125 and 126), from the house state of
script_commands.py: as the test-bed script's 73 starts, the bag (block 0 + 0x630, saves.md, The bag) is written and the test-bed script
after 73 rewritten to `125 or 126 item n 0x8004`, then a cry of 0x8004. Checked, each from a fresh load:
- 126 gives 1 when the first slot holding the item in the item's own pocket has n or more, else 0 (an absent item
  gives 0 for n = 0 too; the item in another pocket is not seen);
- 125 gives 1 when n more fit: in the first slot holding the item, up to 999 (99 in the TMs' pocket); with no slot
  holding it, in a free slot of its pocket, with no limit on n;
- item and n may be variables;
- the cry comes in 125's or 126's frame, so neither waits;
- 123 (give) adds n to the first slot holding the item when it stays within the limit, else to the first free slot
  when none holds it, and gives 0 and changes nothing when neither fits; a new slot takes n as asked; given beside an
  item 2 higher, each pocket's item lands in its own pocket, sorted first in the TMs' and berries' pockets (3 and 4)
  and after it in the other six;
- 124 (take) takes n from the first slot holding the item, gives 0 and changes nothing when it holds fewer, and closes
  an emptied slot up, the others keeping their order;
- 123 and 124 go on in their own frame;
- 128 writes the item's pocket, read through the ARM9's item table (0x020F0CC4, 8 bytes an item, its first halfword
  the member of pl_item_data.narc): Potion 1, Poké Ball 2, TM01 3, item 428 7; 17's member changed to 4's gives 2; an
  item past 0x1D3 gives item 0's; 127 gives 1 for items 328-427 and 0 around them; both through variables, and both
  go on in their frame;
- 679 writes 1 for items 298-313 and 0 around them, the variable written even when it held 0xFFFF.
About 6 min. usage: run.sh script_bag.py ROM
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


def asked(nds: Nds, patch: bytes, slots: list[tuple[int, int, int]], pocket: int | None = None,
          commands=(125, 126), before=None) -> tuple:
    """The cry's argument after `patch` with the bag holding `slots` (offset, item, count), the frames from the
    command to the cry, and the first 4 slots of the pocket at `pocket` as the cry comes."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []

    def on73(addr, size):
        if before:
            before(nds)
        nds.write(BAG, bytes(0x770))
        for off, item, count in slots:
            nds.write(BAG + off, struct.pack("<HH", item, count))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 0x8004, 0, 2))

    seen = []

    def cried(addr, size):
        log.append(("cry", frame[0], nds.register("r0")))
        if pocket is not None and not seen:
            seen.extend(struct.unpack("<8H", nds.read(BAG + pocket, 16)))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: cried}
    for c in commands:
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
    slots_after = [tuple(seen[i:i + 2]) for i in range(0, len(seen), 2)]
    return (cry[2], cry[1] - test, slots_after) if cry and test is not None else (None, None, slots_after)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    def answers(cases):
        got = [asked(nds, words(*c), s) for c, s in cases]
        return [a for a, _, _ in got], {g for _, g, _ in got}

    def changed(cases, pocket):
        got = [asked(nds, words(*c), s, pocket, (123, 124)) for c, s in cases]
        return [(a, after) for a, _, after in got], {g for _, g, _ in got}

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
    empty = (0, 0)
    give = [((123, POTION, 3, 0x8004), [(MEDICINE, POTION, 5)]),
            ((123, POTION, 2, 0x8004), [(MEDICINE, POTION, 998)]),
            ((123, POTION, 1, 0x8004), [(MEDICINE, POTION, 998)]),
            ((123, POTION, 1, 0x8004), [(MEDICINE, 18, 1), (MEDICINE + 8, 19, 1)]),
            ((123, POTION, 1000, 0x8004), [])]
    got, gaps = changed(give, MEDICINE)
    check("123 gives into the first slot, else a free one", got == [
        (1, [(POTION, 8), empty, empty, empty]), (0, [(POTION, 998), empty, empty, empty]),
        (1, [(POTION, 999), empty, empty, empty]), (1, [(18, 1), (POTION, 1), (19, 1), empty]),
        (1, [(POTION, 1000), empty, empty, empty])], got)
    got, more = changed([((123, TM01, 1, 0x8004), [(MACHINES, TM01 + 50, 1)])], MACHINES)
    check("123 sorts the TMs' pocket", got == [(1, [(TM01, 1), (TM01 + 50, 1), empty, empty])], got)
    gaps |= more
    # By pocket: its offset, and an item of it with one 2 higher (the pocket's tab order, saves.md, The bag).
    pockets = [(ITEMS, 68), (MEDICINE, 17), (0x6BC, 1), (MACHINES, 328), (0x5BC, 149), (0x4EC, 137), (0x6F8, 55),
               (0x294, 428)]
    got = []
    for offset, low in pockets:
        a, gap, after = asked(nds, words(123, low, 1, 0x8004), [(offset, low + 2, 1)], offset, (123,))
        got.append((a, after[:2]))
        gaps.add(gap)
    want = [(1, [(low, 1), (low + 2, 1)] if i in (3, 4) else [(low + 2, 1), (low, 1)])
            for i, (_, low) in enumerate(pockets)]
    check("123 sorts pockets 3 and 4 only", got == want, got)
    take = [((124, POTION, 3, 0x8004), [(MEDICINE, POTION, 2), (MEDICINE + 4, POTION, 5)]),
            ((124, POTION, 1, 0x8004), [(MEDICINE, POTION, 1), (MEDICINE + 4, 18, 4), (MEDICINE + 8, 19, 2)]),
            ((124, POTION, 2, 0x8004), [(MEDICINE, 18, 4), (MEDICINE + 4, POTION, 5)])]
    got, more = changed(take, MEDICINE)
    check("124 takes from the first slot and closes it up", got == [
        (0, [(POTION, 2), (POTION, 5), empty, empty]), (1, [(18, 4), (19, 2), empty, empty]),
        (1, [(18, 4), (POTION, 3), empty, empty])], got)
    gaps |= more
    check("123 and 124 go on in their frame", gaps == {0}, gaps)
    table = 0x020F0CC4

    def pocket(item, before=None, command=128):
        return asked(nds, words(command, item, 0x8004), [], commands=(command,), before=before)[:2]

    got = [pocket(i) for i in (POTION, 4, TM01, 428, 0, 0x1D4, 0xFFFF)]
    check("128 gives the item's pocket", [a for a, _ in got][:4] == [1, 2, 3, 7] and got[5][0] == got[4][0]
          and got[6][0] == got[4][0], got)
    gaps = {g for _, g in got}
    moved = pocket(POTION, lambda n: n.w16(table + 8 * POTION, nds.u16(table + 8 * 4)))
    check("128 reads the item table", moved[0] == 2, moved)
    got = [asked(nds, words(40, 0x8005, item, c, 0x8005, 0x8004), [], commands=(c,))[0]
           for c, item in ((128, POTION), (127, TM01))]
    check("127 and 128 take a variable", got == [1, 1], got)
    got = [pocket(i, command=127) for i in (327, TM01, 427, 428)]
    check("127 gives 1 for items 328-427", [a for a, _ in got] == [0, 1, 1, 0], got)
    gaps |= {g for _, g in got} | {moved[1]}
    check("127 and 128 go on in their frame", gaps == {0}, gaps)
    got = [asked(nds, words(40, 0x8004, 0xFFFF, 679, i, 0x8004), [], commands=(679,))[:2] for i in (297, 298, 313, 314)]
    got.append(asked(nds, words(40, 0x8005, 298, 679, 0x8005, 0x8004), [], commands=(679,))[:2])
    check("679 gives 1 for items 298-313", got == [(0, 0), (1, 0), (1, 0), (0, 0), (1, 0)], got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
