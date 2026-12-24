"""The fades of warps (field-movement.md, Fades of a warp): a warp of each kind, by the tile it is taken from and the
two zones' map types, walked in play. Read each frame: the calls of the fade starter 0x0200F174 (the two screens'
styles, the colour, the steps and the ticks a step), the main screen's brightness, the sounds, the player's record
(hidden, place), the camera's angle word, and which part of the picture shows. About 4 min.
usage: run.sh field_warp_fades.py ROM [NAME...]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ZONE, STARTER, SOUND, BRIGHT = 0x0227F430, 0x0200F174, 0x02005748, 0x0400006C
FIELD, CAMERA, ANGLE = 0x80, 0x24, 0x46  # the field system from a script's context, its camera, the angle word
STATUS, HIDDEN, PLACE, TILE = 0x0, 0x200, (0x70, 0x78), (0x64, 0x6C)
UP, DOWN, LEFT, RIGHT = 0, 1, 2, 3
READY, HOLD, WATCH, ONE = 300, 20, 420, 0x10000
W, H, WHITE = 256, 192, 0xF8
# Name, zone, the tile stood on, facing, the key.
CASES = [
    ("mat out, down", 28, 13, 18, DOWN, "down"),
    ("out, right", 110, 10, 7, RIGHT, "right"),
    ("out, left", 109, 1, 7, LEFT, "left"),
    ("out, up", 107, 5, 3, UP, "up"),
    ("mat to a door", 4, 3, 11, DOWN, "down"),
    ("door in", 3, 180, 756, UP, "up"),
    ("glass door in", 418, 177, 843, UP, "up"),
    ("side stairs", 8, 6, 3, RIGHT, "right"),
    ("escalator", 6, 3, 10, LEFT, "left"),
    ("into a cave", 45, 300, 795, DOWN, "down"),
    ("out of a cave", 198, 11, 2, UP, "up"),
    ("cave to cave", 199, 15, 2, UP, "up"),
]


def shown(picture: bytes) -> tuple | None:
    """The box of the map screen's pixels that are not black: first and last line, and the columns of the middle one.
    None for none, "white" where they all are."""
    n, row = 3, 3 * W
    lit = [y for y in range(H) if any(picture[row * y:row * (y + 1)])]
    if not lit:
        return None
    if min(picture[:row * H]) >= WHITE:
        return ("white",)
    middle = (lit[0] + lit[-1]) // 2
    across = [x for x in range(W) if any(picture[row * middle + n * x:row * middle + n * x + 3])]
    return lit[0], lit[-1], across[0], across[-1]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    for name, zone, x, z, facing, key in CASES:
        if sys.argv[2:] and name not in sys.argv[2:]:
            continue
        nds.load(str(sc.HOUSE))
        sc.keys(nds, sc.TO_HER)
        field: list[int] = []

        def on73(_a, _n, field=field, zone=zone, x=x, z=z, facing=facing):
            if not field:
                field.append(nds.u32(nds.register("r0") + FIELD))
                nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, zone, 0, x, z, facing) + words(2))

        nds.hook("exec", sc.handler(nds, 73), on73)
        nds.press("a")
        nds.run(READY)
        nds.hook("exec", sc.handler(nds, 73), None)
        print(f"\n{name}: zone {nds.u32(ZONE)}, tile", tuple(nds.u32(sc.PLAYER_RECORD + t) for t in TILE), flush=True)
        said: list[str] = []

        def on_fade(_a, _n, said=said):
            sp = nds.register("r13")
            said.append("fade " + " ".join(hex(v) for v in (*(nds.register(f"r{k}") for k in range(4)),
                                                              nds.u32(sp), nds.u32(sp + 4))))

        def on_sound(_a, _n, said=said):
            said.append(f"sound {nds.register('r0')}")

        nds.hook("exec", STARTER, on_fade)
        nds.hook("exec", SOUND, on_sound)
        last: dict = {}
        nds.hold(key)
        for frame in range(1, WATCH):
            if frame == HOLD:
                nds.hold()
            nds.run(1, render=1)
            camera = nds.u32(field[0] + CAMERA)
            now = {"zone": nds.u32(ZONE), "bright": hex(nds.u16(BRIGHT)), "shown": shown(nds.screens()),
                   "hidden": bool(nds.u32(sc.PLAYER_RECORD) & HIDDEN),
                   "at": tuple(nds.u32(sc.PLAYER_RECORD + p) / ONE for p in PLACE),
                   "angle": nds.u16(camera + ANGLE) if 0x02000000 <= camera < 0x02400000 else None}
            changed = [f"{k} {v}" for k, v in now.items() if last.get(k, 0) != v]
            if changed or said:
                print(f"  {frame:3}", "; ".join(said + changed), flush=True)
                said.clear()
            last = now
        nds.hook("exec", STARTER, None)
        nds.hook("exec", SOUND, None)
    print("ENDED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
