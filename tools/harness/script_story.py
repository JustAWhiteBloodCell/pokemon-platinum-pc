"""Commands 566 and 780 (script-commands/500-599.md, Commands 566 and 780), from the house state of
script_commands.py: as the test-bed script's 73 starts,
section 27 of the save (the save is block 0 - 0x14; the section at save + 0x14 + the word at save + 0x2002C +
16 x 27) is changed as each case says and the test-bed script after 73 rewritten to `566 v`, then a cry. Group 2 of the section
holds four entries of 0x30 bytes from +0x0C. Checked, each from a fresh load:
- into an empty group, 566 writes entry 0: kind 6, count 0, the date (weekday, day, month, year - 2000) and v and the
  zone's place (1 in the house's zone);
- an entry of kind 6 with a count under 3 stops a second 566 (v 2 after v 1 changes nothing); with its count set to 3
  it is written again, count 0 and v 2;
- with kind 5 in entry 0, entry 1 is written;
- with all four entries of other kinds (1, 2, 3, 5): at counts 0, nothing changes; with counts 1, 2, 3 and 0, entry 2
  (the first counted 3 or more) is written; with 4 in entry 1, entry 1; with 3 in entries 1 and 2, entry 1; with 255
  in entry 0, entry 0; and with entry 0 counted 3 and entry 1 empty, entry 1 (an empty entry first);
- the cry comes in 566's frame;
- 780 (no operands) writes as 566 does, of kind 0x19 with v 1 and place 0: entry 0 into an empty group, a second 780
  changes nothing, an entry of kind 0x19 counted 3 is written again, and past kind 5 entry 1; in its own frame.
About 2 min. usage: run.sh script_story.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
GROUP = 0x0C
ENTRY, ENTRIES = 0x30, 4


def stored(nds: Nds, values: list[int], before=None, command=566, entries=2) -> tuple:
    """After `566 v` for each of `values` and a cry: the first `entries` entries of group 2 as (kind, count, date, v,
    place), and the frames from the last 566 to the cry. With `command` 780, one 780 for each of `values`."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    section = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * 27)
    frame, log, got = [0], [], []
    patch = b"".join(words(566, v) if command == 566 else words(command) for v in values) + words(76, 25, 0, 2)

    def on73(addr, size):
        if before:
            before(nds, section + GROUP)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def entry(at):
        return nds.u8(at), nds.u8(at + 1), nds.read(at + 4, 4).hex(), nds.u16(at + 8), nds.u16(at + 10)

    def cried(addr, size):
        log.append(("cry", frame[0]))
        if not got:
            got.extend([entry(section + GROUP + ENTRY * i) for i in range(entries)])

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): lambda a, n: log.append(("566", frame[0])),
             sc.CRY: cried}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    last = max((f for k, f in log if k == "566"), default=None)
    cry = next((f for k, f in log if k == "cry"), None)
    return (*got, None if None in (last, cry) else cry - last)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    empty = (0, 0, "00000000", 0, 0)
    first = stored(nds, [5])
    date = first[0][2]
    check("566 writes entry 0", first == ((6, 0, date, 5, 1), empty, 0) and date != "00000000", first)
    got = stored(nds, [1, 2])
    check("a second 566 changes nothing", got[:2] == ((6, 0, date, 1, 1), empty), got)

    def counted(n, at):
        nds.write(at, bytes([6, 3, 0, 0]) + bytes(4) + bytes([9, 0, 1, 0]))

    got = stored(nds, [2], counted)
    check("an entry counted 3 is written again", got[:2] == ((6, 0, date, 2, 1), empty), got)

    def other(n, at):
        nds.write(at, bytes([5]))

    got = stored(nds, [7], other)
    check("past an entry of another kind, entry 1", got[0][0] == 5 and got[1] == (6, 0, date, 7, 1), got)

    def full(kinds, counts):
        def fill(n, at):
            for i, (k, c) in enumerate(zip(kinds, counts)):
                nds.write(at + ENTRY * i, bytes([k, c, 0, 0]) + bytes([1, 2, 3, 4]) + bytes([10 + i, 0, 20 + i, 0]))
        return fill

    def kept(i, k, c):
        return (k, c, "01020304", 10 + i, 20 + i)

    others = (1, 2, 3, 5)
    for counts, written in (((0, 0, 0, 0), None), ((1, 2, 3, 0), 2), ((0, 4, 0, 0), 1), ((0, 3, 3, 0), 1),
                            ((255, 0, 0, 0), 0)):
        got = stored(nds, [7], full(others, counts), entries=ENTRIES)
        want = tuple((6, 0, date, 7, 1) if i == written else kept(i, others[i], counts[i]) for i in range(ENTRIES))
        check(f"all four taken, counts {counts}: entry {written}", got[:ENTRIES] == want, got)
    got = stored(nds, [7], full((5, 0, 0, 0), (3, 0, 0, 0)), entries=ENTRIES)
    check("an empty entry before one counted 3", got[:2] == (kept(0, 5, 3), (6, 0, date, 7, 1)), got)
    kind = 0x19
    got = stored(nds, [0], command=780)
    check("780 writes entry 0", got == ((kind, 0, date, 1, 0), empty, 0), got)
    got = stored(nds, [0, 0], command=780)
    check("a second 780 changes nothing", got[:2] == ((kind, 0, date, 1, 0), empty), got)

    def counted780(n, at):
        nds.write(at, bytes([kind, 3, 0, 0]) + bytes(4) + bytes([9, 0, 1, 0]))

    got = stored(nds, [0], counted780, command=780)
    check("780: an entry counted 3 is written again", got[:2] == ((kind, 0, date, 1, 0), empty), got)
    got = stored(nds, [0], other, command=780)
    check("780: past an entry of another kind, entry 1", got[0][0] == 5 and got[1] == (kind, 0, date, 1, 0), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
