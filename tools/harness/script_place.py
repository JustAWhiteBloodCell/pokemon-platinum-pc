"""Command 391, putting a person on a tile (script-commands/300-399.md, Command 391), from the house state of script_commands.py:
as the test-bed script's 73 starts, the test-bed person's tile is read and the test-bed script after 73 rewritten to `391 id x y z facing` and a cry.
Checked, each from a fresh load, as the cry comes:
- on her (id 0) with x + 2, her y, z + 1 and facing 3: +0x64 and +0x6C (tile x, z) move by 2 and 1, +0x70 and +0x78
  become each << 16 + 0x8000, +0x28 becomes 3 with the old facing in +0x30, and +0x68/+0x74 stay on the floor;
- on the player (id 255) the same;
- the operands may be variables (0x8004 holding her new x);
- the cry comes in 391's frame.
About 1 min. usage: run.sh script_place.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402


def placed(nds: Nds, who: int, through_variable=False) -> tuple:
    """Before and after 391 moves `who` by (2, 0, 1) and turns them right: tile (x, y, z), positions (+0x70, +0x74,
    +0x78), facing and old facing, and the frames from 391 to the cry."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    record = sc.HER_RECORD if who == 0 else sc.PLAYER_RECORD
    frame, log, seen = [0], [], []

    def read():
        return (tuple(nds.u32(record + o) for o in (0x64, 0x68, 0x6C)),
                tuple(nds.u32(record + o) for o in (0x70, 0x74, 0x78)), nds.u32(record + 0x28), nds.u32(record + 0x30))

    def on73(addr, size):
        seen.append(read())
        (x, y, z), _, _, _ = seen[0]
        if through_variable:
            patch = words(40, 0x8004, x + 2) + words(391, who, 0x8004, y, z + 1, 3)
        else:
            patch = words(391, who, x + 2, y, z + 1, 3)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(76, 25, 0, 2))

    def cried(addr, size):
        log.append(("cry", frame[0]))
        if len(seen) == 1:
            seen.append(read())

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 391): lambda a, n: log.append(("391", frame[0])),
             sc.CRY: cried}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if len(seen) == 2:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    start = next((f for k, f in log if k == "391"), None)
    cry = next((f for k, f in log if k == "cry"), None)
    return (*seen, None if None in (start, cry) else cry - start)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for who, through in ((0, False), (255, False), (0, True)):
        got = placed(nds, who, through)
        if len(got) < 3:
            check(f"391 on {who}", False, got)
            continue
        before, after, frames = got
        (x, y, z), (_, py, _), facing, _ = before
        (nx, ny, nz), (px, npy, pz), nfacing, old = after
        ok = ((nx, ny, nz) == (x + 2, y, z + 1) and px == ((x + 2) << 16) + 0x8000 and pz == ((z + 1) << 16) + 0x8000
              and npy == py and nfacing == 3 and old == facing and frames == 0)
        check(f"391 on {who}{' through a variable' if through else ''}", ok, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
