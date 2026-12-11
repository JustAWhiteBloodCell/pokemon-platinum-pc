"""Command 702, a count of achievements into a variable (script-commands/700-799.md, Command 702), from the house state of
script_commands.py: as the test-bed script's 73 starts, flags and save section 23 are set as each case says and the test-bed script
after 73 rewritten to `702 0x8004` and a cry of 0x8004, so the cry's argument is the count. Flag n is bit n % 8 of the
byte at block 0 + 0x240 + n / 8; section 23 lies at the save (block 0 - 0x14) + 0x14 + the word at save + 0x2002C +
16 x 23. Checked, each from a fresh load:
- as found it gives 0;
- flag 0x964 set gives 1, and flag 0x96A set as well 2; each of flags 0x968 to 0x96C alone gives 1;
- the u16 at section 23 + 2 x i set to 100 gives 1 for i 0, 2, 4, 6 and 8, and 0 for i 1 and 9; 99 gives 0;
- flags 0x964 and 0x969 and 100 at index 4 give 3;
- the cry comes in 702's frame.
About 3 min. usage: run.sh script_stars.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FLAGS = sc.BLOCK + 0x240
SAVE = 0x0227E1B0 - 0x14


def counted(nds: Nds, flags=(), values=()) -> tuple:
    """702's answer with `flags` set and section 23's u16 (index, value) pairs written, and the frames from 702 to
    the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []
    section = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * 23)

    def on73(addr, size):
        for n in flags:
            at = FLAGS + n // 8
            nds.write(at, bytes([nds.read(at, 1)[0] | 1 << n % 8]))
        for i, v in values:
            nds.w16(section + 2 * i, v)
        patch = words(40, 0x8004, 0x77) + words(702, 0x8004) + words(76, 0x8004, 0, 2)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 702): lambda a, n: log.append(("702", frame[0], 0)),
             sc.CRY: lambda a, n: log.append(("cry", frame[0], nds.register("r0")))}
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
    start = next((e[1] for e in log if e[0] == "702"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    return (cry[2], cry[1] - start) if cry and start is not None else (None, None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    got = counted(nds)
    check("as found", got == (0, 0), got)
    got = [counted(nds, flags)[0] for flags in ((0x964,), (0x964, 0x96A))]
    check("flag 0x964, then 0x96A too", got == [1, 2], got)
    got = [counted(nds, (n,))[0] for n in range(0x968, 0x96D)]
    check("each of flags 0x968-0x96C", got == [1] * 5, got)
    got = [counted(nds, values=((i, 100),))[0] for i in (0, 1, 2, 4, 6, 8, 9)]
    check("section 23 index 0, 1, 2, 4, 6, 8, 9 at 100", got == [1, 0, 1, 1, 1, 1, 0], got)
    got = counted(nds, values=((4, 99),))
    check("index 4 at 99", got[0] == 0, got)
    got = counted(nds, (0x964, 0x969), ((4, 100),))
    check("0x964, 0x969 and index 4", got == (3, 0), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
