"""A running player turns a trainer who looks round (field-movement.md, People who move by themselves): the player is
warped beside the trainer, inside the square of its sight range and off its row and column, and runs (B held, the shoes'
flag set) or walks. Checked: the running player turns the trainer at once to the side the player is on (right, in all
four places), and it keeps to that side until the player is a column away, never up or down.
Printed, not checked: the turn's frame, and the waits drawn by everyone in the zone; a walk is there to compare.
The rule's routine is the explainer's (~/pt-explainer/out/people-own-movement.txt, part 7). About 2 min.
usage: run.sh field_runner_turns.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_warp as sw  # noqa: E402
from field_own_movement import CODE, FACING, HOME, LEFT, RIGHT, UP, DOWN, TILE, WAIT  # noqa: E402
from field_people import FIRST, SIZE  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

SHOES = 0x0227E1B0 + 0x130E
SETTLED, FRAMES = 40, 90
# Zone, code, the trainer's tile, the player's from it, the key held, and the facing the trainer is given first.
PLACES = ((353, 7, 329, 715, 5, -3, "left", UP), (356, 0xB, 554, 711, 3, -3, "left", DOWN),
          (347, 0xB, 215, 646, 3, 2, "left", UP), (353, 7, 329, 715, 2, -5, "down", UP))


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    signed = lambda at: struct.unpack("<i", nds.read(at, 4))[0]  # noqa: E731
    drew: list[int] = []
    nds.hook("exec", WAIT, lambda a, s: drew.append(nds.register("r0")))
    bad = 0
    for zone, code, x, z, dx, dz, key, facing in PLACES:
        for running in (True, False):
            sw.warped(nds, zone, x + dx, z + dz, 1)
            nds.run(SETTLED)
            nds.w16(SHOES, 1)
            who = next(FIRST + SIZE * k for k in range(1, 64) if nds.u32(FIRST + SIZE * k) & 1
                       and nds.u32(FIRST + SIZE * k + CODE) == code
                       and (signed(FIRST + SIZE * k + HOME[0]), signed(FIRST + SIZE * k + HOME[1])) == (x, z))
            nds.w32(who + FACING, facing)
            nds.w32(who + FACING + 4, facing)
            nds.hold(*((key, "b") if running else (key,)))
            seen = []
            for _ in range(FRAMES):
                del drew[:]
                nds.run(1)
                tile = signed(FIRST + TILE[0]) - x, signed(FIRST + TILE[1]) - z
                seen.append((*tile, nds.u32(who + FACING), len(drew)))
            nds.hold()
            turned = next((k for k, s in enumerate(seen) if s[2] != facing), None)
            ways = [s[2] for k, s in enumerate(seen) if turned is not None and k >= turned and s[0] > 1]
            print(f"zone {zone} code {code:#x} {'run' if running else 'walk'}: from {(dx, dz)} to {seen[-1][:2]}, "
                  f"turned at {turned}, facings {sorted(set(ways))}, waits drawn by all {sum(s[3] for s in seen)}")
            if running and (turned is None or set(ways) - {RIGHT if dx > 0 else LEFT}):
                bad += 1
    print("ok" if not bad else f"{bad} differ")
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
