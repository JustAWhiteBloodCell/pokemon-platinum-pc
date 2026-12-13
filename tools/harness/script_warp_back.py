"""Command 516, a warp to the return point (script-commands/500-599.md, Command 516), from the house state of
script_commands.py: as the test-bed script's 73 starts, save section 6's record 3 (block 0 + 0x12BC: zone, warp, x, z
and facing, u32 each) is written and the script after 73 is rewritten to `516` and a cry. As script_warp.py reads
190's: the field system's location record (+0x1C: zone +0, tile x +8, z +0xC) and the player's record (+0x64, +0x6C,
+0x28) as the cry comes, and the frames from 516 to it. Checked, each from a fresh load:
- record 3 of zone 411, no warp (0xFFFFFFFF), tile (5, 6), facing 3: the player goes there, as 190 411 _ 5 6 3 does,
  in 106 frames (190 takes 73);
- zone 412 at (2, 3) facing 1, in 100 frames (190 takes 68);
- with warp 0 in the record instead of none: onto zone 411's warp 0 tile, (105, 875), facing 3.
The explainer named the routine. About 1 min. usage: run.sh script_warp_back.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FIELD, RECORD3 = 0x80, 0x0227E1B0 + 0x12BC
WARP_BACK, CRY = 516, 76
NO_WARP = 0xFFFFFFFF


def warped(nds: Nds, record: tuple) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, seen, field = [0], [], [], []

    def on73(addr, size):
        field.append(nds.u32(nds.register("r0") + FIELD))
        nds.write(RECORD3, struct.pack("<5I", *record))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(WARP_BACK) + words(CRY, 25, 0, 2))

    def cried(addr, size):
        log.append(("cry", frame[0]))
        if not seen:
            location = nds.u32(field[0] + 0x1C)
            seen.append((nds.u32(location), nds.u32(location + 8), nds.u32(location + 0xC),
                         *(nds.u32(sc.PLAYER_RECORD + o) for o in (0x64, 0x6C, 0x28))))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, WARP_BACK): lambda a, n: log.append(("516", frame[0])),
             sc.CRY: cried}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(400):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if seen:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((f for k, f in log if k == "516"), None)
    cry = next((f for k, f in log if k == "cry"), None)
    return (seen[0] if seen else None, None if None in (start, cry) else cry - start)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    got, frames = warped(nds, (411, NO_WARP, 5, 6, 3))
    check("to 411 (5, 6) facing 3 in 106 frames", got == (411, 5, 6, 5, 6, 3) and frames == 106, (got, frames))
    got, frames = warped(nds, (412, NO_WARP, 2, 3, 1))
    check("to 412 (2, 3) facing 1 in 100 frames", got == (412, 2, 3, 2, 3, 1) and frames == 100, (got, frames))
    got, frames = warped(nds, (411, 0, 5, 6, 3))
    check("warp 0 in the record: onto its tile (105, 875)", got == (411, 105, 875, 105, 875, 3), (got, frames))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
