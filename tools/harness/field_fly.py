"""Fly and the towns it offers (field-movement.md, Fly). Fly is used from the party menu as field_party_use.py uses a
move, from `grass-jit.dst` (Route 201, every badge written), and the town map opens with its cursor on Route 201; one
down puts it on Twinleaf Town, then A. The heal points are the table at ARM9 0x020E97B4 (row n at + 16(n - 1): +6 the
outside zone, +8 x, +0xA z, +0xD, +0xE the town's flag number); a town's flag is event flag 0x9B0 + its number. The
explainer named the routines. A frame number counts the first frame of the map's A as 1. Checked, each from a fresh
load:
- in the state, flag 0x9B0 (Twinleaf, row 1) is set and 0x9B1 (Sandgem, row 2) clear; from the house state of
  script_commands.py, 190 to Sandgem Town's outside zone (418) sets 0x9B1; 190 to zone 172, the outside zone of rows 15
  and 20 (their +0xD 0), sets neither 0x9C0 nor 0x9F4;
- Twinleaf: the location becomes row 1's outside tile (411, 116, 886, facing 1) on frame 346, and the heal point (the
  zone word's record +0x68) and the escape location (+0x50) are as they were; left held from 10 frames after the warp
  first turns the player on frame 638 (the turn is decided on 637), and the facing is down before it;
- with flag 0x9B0 cleared before the map opens, the same keys warp nowhere in 900 frames;
- with the heal-point lookup (0x0203A8A0) given row 6's outside zone and tile (3, 176, 784) as it starts: the location
  becomes row 6's outside tile (3, 180, 777, facing 1) on frame 346.
About 2 min. usage: run.sh field_fly.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_party_use as fp  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

LOOKUP = 0x0203A8A0  # heal point by zone, x and z (r0-r2)
TOWNS = 0x9B0


def flag(nds: Nds, n: int) -> bool:
    return bool(nds.u8(sc.BLOCK + 0x240 + n // 8) >> n % 8 & 1)


def set_flag(nds: Nds, n: int, on: bool) -> None:
    a = sc.BLOCK + 0x240 + n // 8
    v = nds.u8(a)
    nds.write(a, bytes([v | 1 << n % 8 if on else v & ~(1 << n % 8)]))


def flown(nds: Nds, before=lambda: None, to: tuple | None = None, hold=None) -> tuple:
    """Fly to Twinleaf by the keys (or, with `to`, the lookup given that zone, x and z): the frame the location
    changes and to what, the heal point and escape location after, and the player's facing by frame."""
    fp.used(nds, "fly", lambda: (nds.write(fp.BADGES, b"\xff"), before()), frames=120)
    if to:
        def given(addr, size):
            for r, v in zip(("r0", "r1", "r2"), to):
                nds.set_register(r, v)
        nds.hook("exec", LOOKUP, given)
    nds.press("down", frames=4, release=12)
    start, moved, facings = fp.location(nds), None, []
    for f in range(900):
        if f < 4:
            nds.hold("a")
        elif hold and moved and f + 1 >= moved[0] + 10:
            nds.hold(hold)
        else:
            nds.hold()
        nds.run(1)
        if moved is None and fp.location(nds) != start:
            moved = (f + 1, fp.location(nds))
        facings.append(nds.u32(sc.PLAYER))
    nds.hold()
    if to:
        nds.hook("exec", LOOKUP, None)
    return moved, nds.u16(fp.HEAL), fp.location(nds, fp.ESCAPE), facings


def entered(nds: Nds, zone: int) -> tuple:
    """From the house state, 190 to the zone's first warp tile: flags 0x9B1, 0x9C0 and 0x9F4."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done = []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, zone, 0, 0, 0, 1) + words(2))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(250)
    nds.hook("exec", sc.handler(nds, 73), None)
    return flag(nds, TOWNS + 1), flag(nds, TOWNS + 16), flag(nds, TOWNS + 68)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    results = []

    def check(name, got, want):
        results.append(got == want)
        print(f"{'ok  ' if got == want else 'FAIL'} {name}: {got}", flush=True)

    nds.load(str(ROOT / ".harness/states/grass-jit.dst"))
    check("towns open in the state", (flag(nds, TOWNS), flag(nds, TOWNS + 1)), (True, False))
    check("190 to Sandgem's zone", entered(nds, 418), (True, False, False))
    check("190 to zone 172", entered(nds, 172), (False, False, False))

    moved, heal, escape, still = flown(nds)
    check("fly to Twinleaf", (moved, heal, escape), ((346, (411, -1, 116, 886, 1)), 1, (411, -1, 105, 876, 0)))
    _, _, _, held = flown(nds, hold="left")
    first = next((f for f in range(900) if held[f] != still[f]), 899)
    check("the pad after landing", (first + 1, still[first - 1]), (638, 1))
    check("twinleaf closed", flown(nds, lambda: set_flag(nds, TOWNS, False))[0], None)
    check("fly to row 6", flown(nds, to=(3, 176, 784))[0], (346, (3, -1, 180, 777, 1)))
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
