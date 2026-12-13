#!/usr/bin/env python3
"""The approach after a sighting (trainer-sight.md, The approach). Route 202 (zone 343) has a trainer at
(166, 813), event 0, range 5, looking down. From the house state of script_commands.py, the test-bed script after 73
is rewritten to warp to zone 343 onto a tile below it, facing down, and end; the sight script then runs.

Frames are counted from 182's handler (F). Logged: the approach task's state word (the task's data, the second
argument of 0x0206806C, at +0), the trainer's next tile z (+0x6C of its record) and the player's facing (+0x28).
Predicted, for distance 3 and distance 1:
- the "!" (state 6) from F+3, state 9 at F+77;
- the trainer's next tile changes at F+141 and every 16 frames after, distance - 1 times;
- the player faces up at F+155 + 16 a step.
A hidden trainer (zone 385, event 4, movement 0x33, at (310, 351)), the player warped onto the tile below it:
- no "!" (no state 6); state 9 at F+19;
- its draw height (+0x80 of its record) is -0x20000 before F+3, then each two frames from F+3: 0, 0x4000, 0x8000,
  0xB000, 0xC000, 0xB000, 0x9000, 0x6000, and 0 from F+19;
- the player faces up at F+97, 58 frames before a trainer that shows the "!".
Prints one line a case, exits 1 if any differs. About 1 min. usage: run.sh tools/harness/field_approach.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ROUTE_202, TRAINER_X, TRAINER_Z, TRAINER_ID = 343, 166, 813, 0
HIDDEN_ZONE, HIDDEN_X, HIDDEN_Z, HIDDEN_ID = 385, 310, 351, 4
DRAW_Y, HIDDEN_DEPTH, RISE_FROM, RISE_TO = 0x80, 0xFFFE0000, 3, 19
RISE = (0, 0x4000, 0x8000, 0xB000, 0xC000, 0xB000, 0x9000, 0x6000)
HIDDEN_TURN = 97
WARP, END, FACING_DOWN, FACING_UP = 190, 2, 1, 0
TASK = 0x0206806C  # the approach task, run each frame
RECORDS, RECORD_SIZE, MOST_RECORDS, IN_USE = 0x022A1A18, 0x128, 48, 0x1
LOCAL_ID, NEXT_Z, FACING = 0x8, 0x6C, 0x28
EMOTE, EMOTE_DONE = 6, 9
EMOTE_FROM, EMOTE_TO, WALK_FROM, STEP, TURN_FROM = 3, 77, 141, 16, 155
FRAMES = 500


def trainer(nds: Nds, local_id: int = TRAINER_ID) -> int | None:
    for k in range(MOST_RECORDS):
        r = RECORDS + RECORD_SIZE * k
        if nds.u32(r) & IN_USE and nds.u32(r + LOCAL_ID) == local_id:
            return r
    return None


def run(nds: Nds, distance: int, hidden: bool = False) -> dict:
    zone, x, z, local_id = (HIDDEN_ZONE, HIDDEN_X, HIDDEN_Z, HIDDEN_ID) if hidden else (
        ROUTE_202, TRAINER_X, TRAINER_Z, TRAINER_ID)
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done, frame, task, start = [False], [0], [], []

    def on73(addr, size):
        if not done[0]:
            done[0] = True
            at = nds.u32(nds.register("r0") + 8) + 2
            nds.write(at, words(WARP, zone, 0, x, z + distance, FACING_DOWN) + words(END))

    def on_task(addr, size):
        if nds.register("r1") not in task:
            task.append(nds.register("r1"))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", sc.handler(nds, 182), lambda a, s: start.append(frame[0]))
    nds.hook("exec", TASK, on_task)
    got = {"states": {}, "steps": [], "turn": None, "rise": []}
    nds.hold("a")
    last_z, last_state = None, None
    for frame[0] in range(FRAMES):
        if frame[0] == 4:
            nds.hold()
        nds.run(1)
        if not start:
            continue
        f = frame[0] - start[0]
        state = nds.u32(task[0]) if task else None
        if state != last_state and state is not None:
            got["states"].setdefault(state, f)
        last_state = state
        r = trainer(nds, local_id)
        z = nds.u32(r + NEXT_Z) if r else None
        if last_z is not None and z != last_z:
            got["steps"].append(f)
        last_z = z
        if r and f <= RISE_TO:
            got["rise"].append(nds.u32(r + DRAW_Y))
        if got["turn"] is None and nds.u32(sc.PLAYER_RECORD + FACING) == FACING_UP:
            got["turn"] = f
    for a in (sc.handler(nds, 73), sc.handler(nds, 182), TASK):
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for distance in (3, 1):
        got = run(nds, distance)
        steps = [WALK_FROM + STEP * k for k in range(distance - 1)]
        ok = (got["states"].get(EMOTE) == EMOTE_FROM and got["states"].get(EMOTE_DONE) == EMOTE_TO
              and got["steps"] == steps and got["turn"] == TURN_FROM + STEP * (distance - 1))
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} distance {distance}: states {got['states']}, steps {got['steps']}, "
              f"turn {got['turn']}", flush=True)
    got = run(nds, 1, hidden=True)
    rise = [HIDDEN_DEPTH] * RISE_FROM + [v for v in RISE for _ in range(2)] + [0]
    ok = (EMOTE not in got["states"] and got["states"].get(EMOTE_DONE) == RISE_TO and got["rise"] == rise
          and got["steps"] == [] and got["turn"] == HIDDEN_TURN)
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} hidden: states {got['states']}, rise {[hex(v) for v in got['rise']]}, "
          f"turn {got['turn']}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
