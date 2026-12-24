"""Push tiles of Fuego Ironworks (field-movement.md, Push tiles), zone 205: a step onto one, then the player's tile,
facing and the sounds each frame, against the rule. The push tiles met are written below; the ways end where the map
bars them, which the check takes from the game (the last tile seen), and the rest from the rule. About 1 min.
usage: run.sh field_push_tiles.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_warp as sw  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

UP, DOWN, LEFT, RIGHT = range(4)
KEYS = ("up", "down", "left", "right")
STEPS = {UP: (0, -1), DOWN: (0, 1), LEFT: (-1, 0), RIGHT: (1, 0)}
TURN = {UP: LEFT, LEFT: DOWN, DOWN: RIGHT, RIGHT: UP}
WAYS = {0x40: RIGHT, 0x41: LEFT, 0x42: UP, 0x43: DOWN}
ZONE, LOADED, BEHAVIOUR = 205, 120, 0xAC
TILE, FACING = (0x64, 0x6C), 0x28
PLAY, STOP, SOUND = 0x02005748, 0x020057A4, 0x658
STEP, HELD, SPIN, TURNS, LOOKS = 16, 2, 16, (4, 8, 12), 14
# The tile stood on, the way stepped, what is held after it, and the tiles of the way.
CASES = {"a short way": (6, 16, DOWN, None, 2), "left held": (6, 16, DOWN, "left", 2),
         "turned three times": (14, 22, RIGHT, None, 36)}


def follow(nds: Nds, name: str, x: int, z: int, way: int, then: str | None, count: int) -> int:
    sw.warped(nds, ZONE, x, z, way)
    nds.run(LOADED)
    frame, sounds = [0], []

    def heard(what: str):
        return lambda a, n: sounds.append((what, frame[0] + 1)) if nds.register("r0") == SOUND else None

    nds.hook("exec", PLAY, heard("play"))
    nds.hook("exec", STOP, heard("stop"))
    record = sc.PLAYER_RECORD

    def now() -> tuple[int, int, int]:
        return (*(nds.u32(record + t) for t in TILE), nds.u32(record + FACING))

    nds.hold(KEYS[way])
    began = None
    while began is None and frame[0] < 20:
        nds.run(1)
        frame[0] += 1
        if now()[:2] != (x, z):
            began = frame[0]            # the frame the step takes its tile
    nds.hold(then) if then else nds.hold()
    wrong, at, first = [], now()[:2], WAYS.get(nds.u16(record + BEHAVIOUR) & 0xFF)
    if began is None or first is None:
        print(f"FAIL {name}: no step onto a push tile ({began}, {at})")
        return 1
    start = began + STEP + HELD
    while frame[0] < start - 1:
        nds.run(1)
        frame[0] += 1
    if now() != (*at, first):
        wrong.append(f"{frame[0] - began}: {now()} before the way begins")
    goes, met = first, 1
    for n in range(count):
        faces, ahead = goes, tuple(v + d for v, d in zip(at, STEPS[goes]))
        for f in range(1, SPIN + 1):
            nds.run(1)
            frame[0] += 1
            tile = WAYS.get(nds.u16(record + BEHAVIOUR) & 0xFF, goes) if f == 1 else tile
            faces = TURN[faces] if f in TURNS else tile if f == SPIN or f == LOOKS and n == count - 1 else faces
            if now() != (*ahead, faces):
                wrong.append(f"tile {n + 1}, frame {f}: {now()}, not {(*ahead, faces)}")
        met += (nds.u16(record + BEHAVIOUR) & 0xFF) in WAYS
        at, goes = ahead, tile
    end = start + SPIN * (count - 1) + LOOKS - 1
    if sounds[:2] != [("play", began + STEP - 1), ("stop", end)]:
        wrong.append(f"sounds {sounds}, not from {began + STEP - 1} to {end}")
    for a in (PLAY, STOP):
        nds.hook("exec", a, None)
    if not then:
        nds.run(30)
        if now() != (*at, goes):
            wrong.append(f"the way goes on to {now()}")
    print(f"{'FAIL' if wrong else 'ok  '} {name}: {count} tiles, {met} push tiles"
          + "".join("\n     " + w for w in wrong[:8]), flush=True)
    return bool(wrong)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    bad = sum(follow(nds, name, *case) for name, case in CASES.items())
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
