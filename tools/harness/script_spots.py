"""Command 812, marking a spot of a seven-spot table (script-commands/800-899.md, Command 812), from the house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to `40 0x8004 mask`, `812 0x8004
table x y` and a cry of 0x8004, so the cry's argument is the mask after it. Checked, each from a fresh load:
- for tables 588, 590 and 592, each spot k of the engine's list sets bit k of an empty mask;
- a tile on no spot, and table 589, change nothing;
- the seventh bit on a mask of 0x7E (or any spot completing 0x7F) gives 0x104;
- a spot hit asks the sound routine (as 73 does) for 0x5CF, and a miss does not (0x5DC, asked in every run here, is
  not 812's);
- the cry comes in 812's frame.
About 2 min. usage: run.sh script_spots.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

# The engine's tables (src/script/commands_field.cpp), written again here as what the game is checked against.
SPOTS = {588: [(4, 7), (5, 5), (5, 9), (7, 7), (9, 5), (9, 9), (10, 7)],
         590: [(3, 7), (5, 7), (7, 5), (7, 7), (7, 9), (9, 7), (11, 7)],
         592: [(5, 5), (5, 7), (5, 9), (7, 7), (9, 5), (9, 7), (9, 9)]}


def marked(nds: Nds, mask: int, table: int, x: int, y: int) -> tuple:
    """The mask after 812, the frames from 812 to the cry, and the sounds asked for from 812 on."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log = [0], []
    patch = words(40, 0x8004, mask) + words(812, 0x8004, table, x, y) + words(76, 0x8004, 0, 2)

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 812): lambda a, n: log.append(("812", frame[0], 0)),
             sc.CRY: lambda a, n: log.append(("cry", frame[0], nds.register("r0"))),
             sc.SOUND: lambda a, n: log.append(("sound", frame[0], nds.register("r0")))}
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
    start = next((e[1] for e in log if e[0] == "812"), None)
    cry = next((e for e in log if e[0] == "cry"), None)
    after = [e[2] for e in log if e[0] == "sound" and start is not None and e[1] >= start and e[2] == 0x5CF]
    return (cry[2], cry[1] - start, after) if cry and start is not None else (None, None, after)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for table, spots in SPOTS.items():
        got = [marked(nds, 0, table, x, y) for x, y in spots]
        check(f"table {table}: spot k sets bit k, with sound 0x5CF", got == [(1 << k, 0, [0x5CF]) for k in range(7)], got)
    got = [marked(nds, 0, 588, 6, 6), marked(nds, 0, 589, 4, 7), marked(nds, 0, 588, 7, 4)]
    check("no spot, table 589, x and y swapped: nothing, no 0x5CF", got == [(0, 0, [])] * 3, got)
    got = [marked(nds, 0x7E, 588, 4, 7)[0], marked(nds, 0x3F, 590, 11, 7)[0], marked(nds, 0x7F, 592, 5, 5)[0]]
    check("completing 0x7F gives 0x104", got == [0x104, 0x104, 0x104], got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
