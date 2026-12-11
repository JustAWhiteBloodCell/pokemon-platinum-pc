"""Command 754, which resets the special slot of save section 10 (script-commands/700-799.md, Command 754), and
commands 302 and
303, whether a record of save section 14 is in use (script-commands/300-399.md, Commands 302 and 303), from the house
state of
script_commands.py: as the test-bed script's 73 starts, the sections are written as each case says and the test-bed
script after 73 rewritten to the case's commands and a cry of 0x8004. Section n lies at the save (block 0 - 0x14) +
0x14 + the word at save + 0x2002C + 16 x n.
Checked, each from a fresh load:
- 754 with the bytes section 10 + 0x6FC to + 0x727 at 0xA5: at the cry the u32 at + 0x700 is 9, + 0x704 to + 0x723
  are 0, and + 0x6FC to + 0x6FF and + 0x724 to + 0x727 still 0xA5; the cry comes in 754's frame;
- the section table gives section 10 at block 0 + 0x20C4 and section 14 at + 0x4644;
- `302 X 0x8004` with 0x8004 at 0x77 first: X 0 as found gives 0; with the u32 at section 14 + 0x74 X set to 0x2345,
  X 0 and X 3 give 1, X 2 (record 3 marked) gives 0; 0x2344 gives 0; the cry comes 1 frame after 302's;
- `303 X 0x8004` the same over section 14's second group, the u32 at + 0x4FC + 0x98 X: X 0 as found gives 0, X 2 and
  X 4 marked give 1, X 1 with record 2 marked gives 0, 0x2344 gives 0; the cry comes 1 frame after 303's.
About 2 min. usage: run.sh script_slots.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
PHOTOS, PHOTO = 0x4FC, 0x98  # 303's records in section 14: where they start, and the size of each


def ran(nds: Nds, command: int, patch: bytes, poke=None) -> tuple:
    """The cry's argument, the frames from `command` to the cry, and section 10 + 0x6FC to + 0x727 at the cry.
    `poke(section)` writes before the script is rewritten."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, seen = [0], [], []

    def section(n):
        return SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * n)

    def on73(addr, size):
        if poke:
            poke(nds, section)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 0x8004, 0, 2))

    def oncry(addr, size):
        log.append(("cry", frame[0], nds.register("r0")))
        seen.append(nds.read(section(10) + 0x6FC, 0x2C))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, command): lambda a, n: log.append(("cmd", frame[0], 0)),
             sc.CRY: oncry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if seen:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((e[1] for e in log if e[0] == "cmd"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    return (cry[2], cry[1] - start, seen[0]) if cry and start is not None else (None, None, None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    # Where the sections lie in block 0 (the save's u32 at + 0x2002C + 16 n), as formats::Save reads them.
    nds.load(str(sc.HOUSE))
    table = [nds.u32(SAVE + 0x2002C + 16 * n) for n in (10, 14)]
    check("sections 10 and 14 at block 0 + 0x20C4 and + 0x4644", table == [0x20C4, 0x4644], [hex(t) for t in table])

    _, gap, slot = ran(nds, 754, words(754), lambda n, s: n.write(s(10) + 0x6FC, bytes([0xA5]) * 0x2C))
    want = bytes([0xA5]) * 4 + (9).to_bytes(4, "little") + bytes(0x20) + bytes([0xA5]) * 4
    check("754", gap == 0 and slot == want, (gap, slot and slot.hex(" ")))

    def record(x, word=0x2345):
        return lambda n, s: n.w32(s(14) + 0x74 * x, word)

    for name, x, poke, answer in (("302 0 as found", 0, None, 0), ("302 0 marked", 0, record(0), 1),
                                  ("302 3 marked", 3, record(3), 1), ("302 2, record 3 marked", 2, record(3), 0),
                                  ("302 0 at 0x2344", 0, record(0, 0x2344), 0)):
        value, gap, _ = ran(nds, 302, words(40, 0x8004, 0x77) + words(302, x, 0x8004), poke)
        check(name, value == answer and gap == 1, (value, gap))

    def photo(x, word=0x2345):
        return lambda n, s: n.w32(s(14) + PHOTOS + PHOTO * x, word)

    for name, x, poke, answer in (("303 0 as found", 0, None, 0), ("303 2 marked", 2, photo(2), 1),
                                  ("303 4 marked", 4, photo(4), 1), ("303 1, photo 2 marked", 1, photo(2), 0),
                                  ("303 2 at 0x2344", 2, photo(2, 0x2344), 0)):
        value, gap, _ = ran(nds, 303, words(40, 0x8004, 0x77) + words(303, x, 0x8004), poke)
        check(name, value == answer and gap == 1, (value, gap))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
