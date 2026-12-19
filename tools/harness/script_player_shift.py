"""Command 107, the player's drawing and the camera shifted (script-commands/100-199.md, Command 107), from the house
state of script_commands.py: the test-bed script after 73 is rewritten, as 73 starts. The explainer named the routine
and the fields: the player's record +0x88, +0x8C, +0x90 (a draw offset, as fixed point with 12 fraction bits), and the
camera at the field system (script context +0x80) +0x24, its position at +0x14 and its target at +0x20. Checked:
- `107 8 2 3`: the offset becomes (8, 2, 3) x 0x1000, and the camera's position and target move by as much;
- then `107 1 0 0`: the offset becomes (1, 0, 0) x 0x1000 (replaced), and the camera moves 0x1000 more (added);
- `107 0xFFF8 0 0`: the value is read without a sign (0xFFF8 x 0x1000);
- the player's tile (+0x64, +0x6C) does not change;
- `107 8 2 3` then 190 to the house's own zone at (2, 3): after the warp the offset is 0 and the camera is where the
  same warp without 107 leaves it.
About 2 min. usage: run.sh script_player_shift.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SHIFT, FIELD, CAMERA, POSITION, TARGET, OFFSET, ONE = 107, 0x80, 0x24, 0x14, 0x20, 0x88, 0x1000


def vector(nds: Nds, at: int) -> tuple:
    return tuple(nds.u32(at + 4 * k) for k in range(3))


def ran(nds: Nds, patch: bytes, warp: bool = False) -> dict:
    """`patch` then a cry, and with `warp` 190 to the house's zone at (2, 3) before the cry: the player's offset and
    tile and the camera's position and target as 73 starts (before) and as the cry comes (after)."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {}

    def look() -> dict:
        camera = nds.u32(got["field"] + CAMERA)
        return {"offset": vector(nds, sc.PLAYER_RECORD + OFFSET), "position": vector(nds, camera + POSITION),
                "target": vector(nds, camera + TARGET),
                "tile": (nds.u32(sc.PLAYER_RECORD + 0x64), nds.u32(sc.PLAYER_RECORD + 0x6C))}

    def on73(addr, size):
        if "field" in got:
            return
        got["field"] = nds.u32(nds.register("r0") + FIELD)
        got["before"] = look()
        zone = nds.u32(nds.u32(got["field"] + 0x1C))
        tail = words(190, zone, 0, 2, 3, 1) if warp else b""
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + tail + words(76, 25, 0, 2))

    def cried(addr, size):
        if "after" not in got:
            got["after"] = look()

    hooks = {sc.handler(nds, 73): on73, sc.CRY: cried}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(400):
        if f == 4:
            nds.hold()
        nds.run(1)
        if "after" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def moved(got: dict, part: str) -> tuple:
    return tuple((a - b) & 0xFFFFFFFF for a, b in zip(got["after"][part], got["before"][part]))


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}" + ("" if ok else f" (predicted {want})"), flush=True)

    one = ran(nds, words(SHIFT, 8, 2, 3))
    check("107 8 2 3: the offset", one["after"]["offset"], (8 * ONE, 2 * ONE, 3 * ONE))
    check("107 8 2 3: the camera's position moved", moved(one, "position"), (8 * ONE, 2 * ONE, 3 * ONE))
    check("107 8 2 3: the camera's target moved", moved(one, "target"), (8 * ONE, 2 * ONE, 3 * ONE))
    check("107 8 2 3: the tile kept", one["after"]["tile"], one["before"]["tile"])
    two = ran(nds, words(SHIFT, 8, 2, 3) + words(SHIFT, 1, 0, 0))
    check("then 107 1 0 0: the offset replaced", two["after"]["offset"], (ONE, 0, 0))
    check("then 107 1 0 0: the camera moved by both", moved(two, "position"), (9 * ONE, 2 * ONE, 3 * ONE))
    far = ran(nds, words(SHIFT, 0xFFF8, 0, 0))
    check("107 0xFFF8 0 0: read without a sign", far["after"]["offset"], (0xFFF8 * ONE, 0, 0))
    plain = ran(nds, b"", warp=True)
    shifted = ran(nds, words(SHIFT, 8, 2, 3), warp=True)
    check("107 then a warp: the offset", shifted["after"]["offset"], (0, 0, 0))
    check("107 then a warp: the camera as without 107", shifted["after"]["position"], plain["after"]["position"])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
