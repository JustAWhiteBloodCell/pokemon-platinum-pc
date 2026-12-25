"""The Pastoria Gym's water and tiles 0x56-0x58 (field-movement.md, The Pastoria Gym), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to a warp (190) into the gym,
zone 122, onto a tile, and 2; the zone's level script runs 367, so the water is at level 1 (32.0). 200 frames on, the
player's height (record + 0x74) may be written, and up is pressed for one step. Checked, each from a fresh load:
- from (13, 36), at 32.0, up onto (13, 35), behaviour 0x57: the player moves, at 32.0; at 0 or 64.0, written, they stay;
- from (13, 22), at 0, up onto (13, 21), behaviour 0x56: the player moves, at 0; at 32.0, written, they stay;
- from the door, (13, 42) at 64.0, up 16 tiles: the player comes down the stairs to 32.0 at (13, 37) and stays at
  32.0, the water's height, to (13, 26), crossing the 0x57 tiles at z 35, 33, 29 and 27.
- the switch on (3, 6) pressed (script_water_switch.py), which puts the water at level 2, then the player's record moved
  beside a tile of behaviour 0x58: from (6, 28) up onto (6, 27) and from (6, 24) down onto (6, 25) they move at 64.0, and
  stay at 32.0 and 0. The step the other way is the control: a record moved farther off, as to (1, 37), cannot walk at
  all. With the water at level 0 they stay on (6, 28) at 64.0 too.
The explainer named the rule. About 2 min. usage: run.sh field_water.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_water_switch  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

GYM = 122
LEVEL = {0: 0, 1: 0x20000, 2: 0x40000}  # the heights of the water's levels, 20.12
STEP = 16  # frames up is held, then as many with no key


def where(nds: Nds) -> tuple:
    return (nds.u32(sc.PLAYER_RECORD + 0x64), nds.u32(sc.PLAYER_RECORD + 0x6C),
            struct.unpack("<i", nds.read(sc.PLAYER_RECORD + 0x74, 4))[0])


def walked(nds: Nds, x: int, z: int, height, steps: int = 1) -> list:
    """From (x, z) after the warp, the height written (or not) and `steps` steps up: the player at each step."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, GYM, 0, x, z, 0, 2))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hold("a")
    for f in range(200):
        if f == 4:
            nds.hold()
        nds.run(1)
    nds.hook("exec", sc.handler(nds, 73), None)
    if height is not None:
        nds.w32(sc.PLAYER_RECORD + 0x74, height)
    trail = [where(nds)]
    for _ in range(steps):
        nds.hold("up")
        nds.run(STEP)
        nds.hold()
        nds.run(STEP)
        trail.append(where(nds))
    return trail


def put(nds: Nds, x: int, z: int, height: int) -> None:
    """Moves the player's record to a tile near by: its tile and the one before, and its place in 16.16."""
    at = {0x58: x, 0x60: z, 0x64: x, 0x6C: z, 0x70: (x << 16) + 0x8000, 0x74: height, 0x78: (z << 16) + 0x8000}
    for offset, value in at.items():
        nds.w32(sc.PLAYER_RECORD + offset, value)
    nds.run(4)


def stepped(nds: Nds, x: int, z: int, height: int, key: str) -> tuple:
    """Where a press of `key` takes the player, put on (x, z) at `height`."""
    put(nds, x, z, height)
    nds.hold(key)
    for _ in range(40):
        nds.run(1)
        if where(nds)[:2] != (x, z):
            break
    nds.hold()
    nds.run(20)
    return where(nds)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for (x, z), height, want in (((13, 36), None, (13, 35, LEVEL[1])), ((13, 36), LEVEL[0], (13, 36, LEVEL[0])),
                                 ((13, 36), LEVEL[2], (13, 36, LEVEL[2])), ((13, 22), None, (13, 21, LEVEL[0])),
                                 ((13, 22), LEVEL[1], (13, 22, LEVEL[1]))):
        got = walked(nds, x, z, height)
        check(f"up from {(x, z)} at {height}", got[-1] == want, got)
    got = walked(nds, 13, 42, None, 16)
    tiles = [(t[0], t[1]) for t in got]
    check("up from the door", tiles == [(13, 42 - k) for k in range(17)] and got[0][2] == LEVEL[2]
          and all(t[2] == LEVEL[1] for t in got[5:]), got)
    for level, switch in ((2, (3, 6)), (0, (9, 14))):
        script_water_switch.pressed(nds, *switch, 1)
        nds.run(120)
        for (x, z), key, back, step in (((6, 28), "up", "down", -1), ((6, 24), "down", "up", 1)):
            control = stepped(nds, x, z, LEVEL[2], back)
            check(f"level {level}, the control from {(x, z)}", control[:2] == (x, z - step), control)
            for height in LEVEL.values():
                got = stepped(nds, x, z, height, key)
                enters = level == 2 and height == LEVEL[2]
                check(f"level {level}, {key} from {(x, z)} at {height}", got == (x, z + step * enters, height), got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
