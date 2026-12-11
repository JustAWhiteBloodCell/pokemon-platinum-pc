"""Command 190, a warp to a tile of a zone (script-commands/100-199.md, Command 190), from the house state of
script_commands.py:
as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to `190 zone unused x z facing` and a cry. The field
system is at script context +0x80, its location record at +0x1C (+0 the zone, +8 tile x, +0xC tile z). Checked, each
from a fresh load, as the cry comes:
- to the zone her house's warp 0 leads to (read from the event data), tile (5, 6), facing 3: the location record
  holds the zone and tile, the player's record (+0x64, +0x6C, +0x28) the tile and facing;
- the same with the unused operand changed and through variables;
- the frames from 190 to the cry, the same in each case;
- the same zone as the house, tile (2, 3), facing 1.
About 2 min. usage: run.sh script_warp.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FIELD = 0x80


def warped(nds: Nds, zone: int | None, x: int, z: int, facing: int, unused=0, through_variable=False) -> tuple:
    """After `190 zone unused x z facing` (zone None: where warp 0 leads) and a cry: the location record's zone, x and
    z, the player's +0x64, +0x6C and +0x28, the zone asked, and the frames from 190 to the cry (None: no cry)."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, log, seen, asked, field = [0], [], [], [], []

    def on73(addr, size):
        field.append(nds.u32(nds.register("r0") + FIELD))
        events = nds.u32(field[0] + 0x14)
        target = nds.u16(nds.u32(events + 0x18) + 4) if zone is None else zone
        asked.append(target)
        if through_variable:
            patch = (words(40, 0x8004, target) + words(40, 0x8005, x) + words(40, 0x8006, z) + words(40, 0x8007, facing)
                     + words(190, 0x8004, unused, 0x8005, 0x8006, 0x8007))
        else:
            patch = words(190, target, unused, x, z, facing)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def cried(addr, size):
        log.append(("cry", frame[0]))
        if not seen:
            location = nds.u32(field[0] + 0x1C)
            seen.append((nds.u32(location), nds.u32(location + 8), nds.u32(location + 0xC),
                         *(nds.u32(sc.PLAYER_RECORD + o) for o in (0x64, 0x6C, 0x28))))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 190): lambda a, n: log.append(("190", frame[0])),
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
    start = next((f for k, f in log if k == "190"), None)
    cry = next((f for k, f in log if k == "cry"), None)
    return (seen[0] if seen else None, asked[0] if asked else None,
            None if None in (start, cry) else cry - start)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    frames = []
    for name, kwargs in (("to warp 0's zone", {}), ("unused 77", {"unused": 77}),
                         ("through variables", {"through_variable": True})):
        got = warped(nds, None, 5, 6, 3, **kwargs)
        place, zone, n = got
        frames.append(n)
        check(name, place == (zone, 5, 6, 5, 6, 3) and n is not None, got)
    check("the same frames each time", len(set(frames)) == 1, frames)
    got = warped(nds, 0x19C, 2, 3, 1)
    check("within the house's zone", got[0] == (0x19C, 2, 3, 2, 3, 1) and got[2] is not None, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
