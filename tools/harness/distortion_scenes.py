"""The Distortion World's scenes and turns, frame by frame (distortion-world.md, Step triggers and sequences, Plane
transitions), from the test-bed script by distortion_floors.py's way in. Checked: a sequence's step routine runs in
every second frame; how many steps ops 1, 11, 12, 13 and 14 take; the frames of op 0's hop and of a turn onto a wall.
About 4 min. usage: run.sh tools/harness/distortion_scenes.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import distortion_floors as floors  # noqa: E402
import script_commands as sc  # noqa: E402
from distortion_floors import check  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

OPS, OP_COUNT, MOST_STEPS = 0x02253BE4, 18, 12  # the table of each op's list of step routines
OVERLAY = range(0x02240000, 0x02260000)
STEP = 2  # frames between two steps
DRAWN = 0x70  # in the player's record: the drawn position
UP, LEFT = 0, 2
# The zone, the tile before the trigger, the key and its facing, 0x4055, the frames to run, the op and its steps from
# the first routine to the last.
SCENES = [(579, 86, 54, "up", UP, 5, 860, 12, 379), (579, 101, 67, "left", LEFT, 5, 760, 13, 323),
          (579, 81, 67, "left", LEFT, 5, 860, 14, 372), (582, 15, 15, "up", UP, 12, 720, 11, 298)]
PLATFORMS = (575, 33, 37, "up", UP, 5, 300)
PLATFORM_STEPS, HOP_FRAMES = 1 + 12 + 32, 48
TURN = (574, 13, 49, "left", LEFT, 5)
WALK_FRAMES, TURN_FRAMES = 18, 32


def routines(nds):
    """Each step routine of the ops: its address to the ops it serves."""
    found = {}
    for op in range(OP_COUNT):
        steps = nds.u32(OPS + 4 * op)
        for k in range(MOST_STEPS):
            routine = nds.u32(steps + 4 * k)
            if routine not in OVERLAY:
                break
            found.setdefault(routine & ~1, set()).add(op)
    return found


def drawn(nds):
    return tuple(nds.u32(sc.PLAYER_RECORD + DRAWN + 4 * k) for k in range(3))


def play(nds, zone, x, z, key, facing, story, frames):
    """Steps onto the trigger: the frames each op's routines ran in, and those the player's drawn place changed in."""
    floors.enter(nds, zone, x, z, facing, story)
    ran, moved, frame = {}, [], [0]
    found = routines(nds)
    for routine, ops in found.items():
        nds.hook("exec", routine,
                 lambda _a, _n, ops=ops: [ran.setdefault(op, []).append(frame[0]) for op in ops])
    before, last = floors.tile(nds), drawn(nds)
    for frame[0] in range(frames):
        nds.hold(*((key,) if floors.tile(nds) == before else ()))
        nds.run(1)
        if drawn(nds) != last:
            last = drawn(nds)
            moved.append(frame[0])
    nds.hold()
    for routine in found:
        nds.hook("exec", routine, None)
    return ran, moved


def main():
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    for *way, op, steps in SCENES:
        ran, _ = play(nds, *way)
        frames = sorted(set(ran.get(op, [])))
        length = (frames[-1] - frames[0]) / STEP + 1 if frames else 0
        check(f"op {op} takes {steps} steps of {STEP} frames", abs(length - steps) <= 1, length)
        gaps = {b - a for a, b in zip(frames[2:], frames[3:])}
        check(f"op {op} steps in every second frame", gaps <= {STEP}, gaps)

    ran, moved = play(nds, *PLATFORMS)
    hop, platform = sorted(set(ran.get(0, []))), sorted(set(ran.get(1, [])))
    first = [f for f in platform if hop and f <= hop[0]]
    length = (first[-1] - first[0]) / STEP + 1 if first else 0
    check(f"op 1 takes {PLATFORM_STEPS} steps", abs(length - PLATFORM_STEPS) <= 1, length)
    hopped = [f for f in moved if hop and hop[0] <= f <= hop[-1]]
    length = hopped[-1] - hopped[0] + STEP if hopped else 0
    check(f"op 0's hop takes {HOP_FRAMES} frames", abs(length - HOP_FRAMES) <= 1, length)

    floors.enter(nds, *(TURN[k] for k in (0, 1, 2, 4, 5)))
    moved, last = [], drawn(nds)
    nds.hold(TURN[3])
    for f in range(WALK_FRAMES + TURN_FRAMES + 2 * STEP):
        nds.run(1)
        if drawn(nds) != last:
            last = drawn(nds)
            moved.append(f)
    nds.hold()
    turned = [f for f in moved if f >= WALK_FRAMES]
    length = turned[-1] - turned[0] + STEP if turned else 0
    check(f"a turn onto a wall takes {TURN_FRAMES} frames", abs(length - TURN_FRAMES) <= 1, length)
    nds.close()
    print(f"{len(floors.FAILED)} failed")
    sys.exit(bool(floors.FAILED))


if __name__ == "__main__":
    main()
