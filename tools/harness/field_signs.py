"""A on a sign, the event file's background events (events.md, Signs; talking.md, Signs), from the house state of
script_commands.py as in field_faced.py: the test-bed script after 73 is rewritten to a warp (190) and 2, and A is
pressed from frame 300 to 304. The scripts the field starts (0x0203E880, number in r1) are logged within 120 frames.
Cases are in `CASES`: a place and facing, and the scripts expected.
About 20 s. usage: run.sh field_signs.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

START = 0x0203E880  # the field's start of a script (talking.md)
TILE_X, TILE_Z = 0x58, 0x60  # the player's record: its tile
UP, DOWN, LEFT, RIGHT = 0, 1, 2, 3


def started(nds: Nds, warp: tuple, key: str = "a") -> list:
    """The scripts `key` starts; for a walk key, the player's tile after it is held."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    rewritten, starts, pressed = [], [], []

    def on73(addr, size):
        if not rewritten:
            rewritten.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, *warp) + words(2))

    def on_start(addr, size):
        if pressed:
            starts.append(nds.register("r1"))

    hooks = {sc.handler(nds, 73): on73, START: on_start}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(296)
    pressed.append(1)
    nds.hold(key)
    nds.run(4 if key == "a" else 60)
    nds.hold()
    nds.run(116)
    for a in hooks:
        nds.hook("exec", a, None)
    if key != "a":
        return [nds.u32(sc.PLAYER_RECORD + TILE_X), nds.u32(sc.PLAYER_RECORD + TILE_Z)]
    return starts


CASES = [
    # Valley Windworks (zone 200): the door's sign, script 4, kind 0, facing word 0, on (243, 654).
    ("door sign from below", (200, 0, 243, 655, UP), [4]),
    ("door sign from the left", (200, 0, 242, 654, RIGHT), []),
    ("door sign facing away", (200, 0, 243, 655, DOWN), []),
    # The door's tile (blocked, behaviour 0x69) holds a warp the zone's level script moves away (394) until flag 271:
    # walking up does not enter it (field-movement.md, Warps).
    ("locked door: up does not enter", (200, 0, 243, 655, UP), [243, 655], "up"),
    # Its kind-2 event, script 8000, facing word 4, on (236, 651).
    ("kind 2 from below", (200, 0, 236, 652, UP), [8000]),
    ("kind 2 from the left", (200, 0, 235, 651, RIGHT), [8000]),
    ("kind 2 from the right", (200, 0, 237, 651, LEFT), [8000]),
    ("kind 2 from above", (200, 0, 236, 650, DOWN), [8000]),
    ("door sign from the right", (200, 0, 244, 654, LEFT), []),
    ("door sign from above", (200, 0, 243, 653, DOWN), []),
    # Zone 10's sign, script 7, facing word 2, on (1, 4); zone 306's, script 1, facing word 3, on (40, 5).
    ("word 2 facing left", (10, 0, 2, 4, LEFT), [7]),
    ("word 2 facing up", (10, 0, 1, 5, UP), []),
    ("word 3 facing right", (306, 0, 39, 5, RIGHT), []),
    ("word 3 facing up", (306, 0, 40, 6, UP), []),
    ("word 3 facing down", (306, 0, 40, 4, DOWN), [1]),
    ("word 3 facing left", (306, 0, 41, 5, LEFT), []),
    # Zone 136's sign, script 1, facing word 1, on (12, 6).
    ("word 1 facing right", (136, 0, 11, 6, RIGHT), [1]),
]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    results = []
    for name, warp, want, *key in CASES:
        got = started(nds, warp, *key)
        results.append(got == want)
        print(f"{'ok  ' if got == want else 'FAIL'} {name}: {got}", flush=True)
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
