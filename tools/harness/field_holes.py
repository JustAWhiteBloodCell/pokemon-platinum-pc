#!/usr/bin/env python3
"""A boulder sinking into a Distortion World pit (boulder-holes.md), from the house state of
script_commands.py: the test-bed script after 73 is rewritten to warp (190) to zone 579 at (74, 68) facing right, wait,
set flag 0x962 (Strength; the warp clears it) and end. Boulder 0x80 stands on (75, 68); the hole table's row (76, 68)
has value 17, a pit. Right is held from frame 400 to 440.
Checked, with T the frame the boulder's tile (+0x58) becomes 76:
- T is 31 frames after the push begins (the first frame its record's status changes);
- its height (+0x74) is 0x810000 until T + 3, then drops 0x8000 every 2 frames to 0x730000 at T + 57;
- at T + 57 the progress word's set routine (ov9 0x02249DC8) is called with bit 3 and its clear routine
  (0x02249DE4) with bit 0, and the boulder's zone word (+0xC) is then 0x244, zone 580, where it is listed after;
- the player stays on (74, 68).
About 30 s. usage: run.sh tools/harness/field_holes.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ZONE, PLAYER_X, Z, BOULDER_ID, PIT_X = 579, 74, 68, 0x80, 76
WARP, WAIT, SET_FLAG, END, FACING_RIGHT, STRENGTH = 190, 3, 30, 2, 3, 0x962
RECORDS, RECORD_SIZE, MOST, IN_USE = 0x022A1A18, 0x128, 48, 0x1
LOCAL_ID, ZONE_WORD, TILE_X, HEIGHT = 0x8, 0xC, 0x58, 0x74
SET_BIT, CLEAR_BIT = 0x02249DC8, 0x02249DE4
PUSH_FROM, PUSH_TO, FRAMES = 400, 440, 520
START_HEIGHT, FLOOR, STEP = 0x810000, 0x730000, 0x8000
REACHED, FIRST_DROP, EVERY, LANDED = 31, 3, 2, 57
SUNK_ZONE, SUNK_BIT, START_BIT = 0x244, 3, 0


def boulder(nds: Nds) -> int | None:
    for k in range(MOST):
        r = RECORDS + RECORD_SIZE * k
        if nds.u32(r) & IN_USE and nds.u32(r + LOCAL_ID) == BOULDER_ID:
            return r
    return None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done, frame, calls = [False], [0], []

    def on73(addr, size):
        if not done[0]:
            done[0] = True
            at = nds.u32(nds.register("r0") + 8) + 2
            nds.write(at, words(WARP, ZONE, 0, PLAYER_X, Z, FACING_RIGHT) + words(WAIT, 60, 0x8004)
                      + words(SET_FLAG, STRENGTH) + words(END))

    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", SET_BIT, lambda a, s: calls.append((frame[0], "set", nds.register("r1"))))
    nds.hook("exec", CLEAR_BIT, lambda a, s: calls.append((frame[0], "clear", nds.register("r1"))))
    nds.hold("a")
    status0, began, reached, heights = None, None, None, []
    for frame[0] in range(FRAMES):
        if frame[0] == 4:
            nds.hold()
        if frame[0] == PUSH_FROM:
            nds.hold("right")
        if frame[0] == PUSH_TO:
            nds.hold()
        nds.run(1)
        r = boulder(nds)
        if r is None or frame[0] < PUSH_FROM:
            status0 = nds.u32(r) if r else None
            continue
        if began is None and nds.u32(r) != status0:
            began = frame[0]
        if reached is None and nds.u32(r + TILE_X) == PIT_X:
            reached = frame[0]
        heights.append((frame[0], struct.unpack("<i", nds.read(r + HEIGHT, 4))[0]))
    r = boulder(nds)
    zone = nds.u32(r + ZONE_WORD) & 0xFFFF if r else None
    player = (nds.u32(sc.PLAYER_RECORD + TILE_X), nds.u32(sc.PLAYER_RECORD + TILE_X + 8))
    nds.close()
    drops, last = [], START_HEIGHT
    for f, h in heights:
        if h != last:
            drops.append((f - reached, h))
            last = h
    want = [(FIRST_DROP + EVERY * k, max(FLOOR, START_HEIGHT - STEP * (k + 1)))
            for k in range((START_HEIGHT - FLOOR) // STEP)]
    landed = reached + LANDED if reached is not None else None
    checks = {
        "reached 31 frames into the push": began is not None and reached == began + REACHED,
        "drops": drops == want,
        "bits": [c for c in calls if c[0] == landed] == [(landed, "set", SUNK_BIT), (landed, "clear", START_BIT)],
        "zone word 580": zone == SUNK_ZONE,
        "player stays": player == (PLAYER_X, Z),
    }
    failed = 0
    for name, ok in checks.items():
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}", flush=True)
    if failed:
        print(f"began {began}, reached {reached}, drops {drops[:4]}...{drops[-2:]}, calls {calls}, "
              f"zone {zone}, player {player}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
