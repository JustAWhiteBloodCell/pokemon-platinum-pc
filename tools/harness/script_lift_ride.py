"""Commands 603 and 604, the lifts of Iron Island and the Pokémon League (script-commands/600-699.md, Commands 603 and 604), from
the house state of script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to a warp
(190) onto the lift's tile, 604 once or twice, a cry and 2. The zone's level script runs 603 on arrival. Logged by
frame: each 604 with the map block (save section 10 + 0x700: kind, then data halfwords floor +4, row +6) and the
player's height, sounds 0x611, 0x614 and 0x61A starting, 0x611 and 0x614 stopping, and the cry. Checked:
- zone 291 from (11, 23), whose arrival z is not 26: 603 gives kind 7, row 0, floor 1; 604 rides down to floor 0 in
  262 frames to the cry with 0x611, the player at 16.0; a second 604 rides up to floor 1 in 262, the player at 144.0;
- zone 291 from (11, 26), whose arrival z is 26: floor 0, up in 262 frames; the player, off the lift, stays at 16.0;
- zone 294 from (9, 11): row 2, floor 1, down in 262 frames;
- zone 176 from (8, 15), whose arrival z is 15: row 3, floor 0, up in 166 frames with 0x614 (the fast lift), the
  player at 160.0;
- zone 176 from (8, 16): floor 1, where the one-way lift does nothing: the cry comes 2 frames after the 604, no sound;
- each ride: its sound starts 2 frames after the 604 and stops 4 before the cry, and 0x61A starts 2 before the cry.
The explainer named the routines and the table. About 1 min. usage: run.sh script_lift_ride.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
RIDE = 604
SOUND, STOP = 0x02005748, 0x020057A4
SLOW, FAST, ARRIVED = 0x611, 0x614, 0x61A
LIFT_KIND = 7
FRAMES = 1200


def rode(nds: Nds, zone: int, x: int, z: int, rides: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    block = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * 10) + 0x700
    frame = [0]
    got = {"604": [], "start": [], "stop": [], "arrived": [], "cry": None}

    def height():
        return struct.unpack("<i", nds.read(sc.PLAYER_RECORD + 0x74, 4))[0] / 4096

    def block_now():
        floor, row = struct.unpack("<HH", nds.read(block + 4, 4))
        return nds.u32(block), row, floor

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, zone, 0, x, z, 0, *[RIDE] * rides, 76, 25, 0, 2))

    def sound(addr, size):
        r0 = nds.register("r0")
        if r0 in (SLOW, FAST):
            got["start"].append((frame[0], r0))
        elif r0 == ARRIVED:
            got["arrived"].append(frame[0])

    def stop(addr, size):
        if nds.register("r0") in (SLOW, FAST):
            got["stop"].append(frame[0])

    def cry(addr, size):
        if got["cry"] is None:
            got["cry"] = (frame[0], block_now(), height())

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, RIDE): lambda a, n: got["604"].append(
        (frame[0], block_now(), height())), SOUND: sound, STOP: stop, sc.CRY: cry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if got["cry"]:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    # zone, tile, rides, the row and each floor from the first, the sound, frames a ride, the height at the end
    cases = ((291, (11, 23), 2, 0, (1, 0, 1), SLOW, 262, 144.0), (291, (11, 26), 1, 0, (0, 1), SLOW, 262, 16.0),
             (294, (9, 11), 1, 2, (1, 0), SLOW, 262, 16.0),
             (176, (8, 15), 1, 3, (0, 1), FAST, 166, 160.0))
    for zone, (x, z), rides, row, floors, sound, frames, end in cases:
        got = rode(nds, zone, x, z, rides)
        if got["cry"] is None:
            failed += 1
            print(f"FAIL {zone}: no cry {got}", flush=True)
            continue
        starts = [p[0] for p in got["604"]] + [got["cry"][0]]
        seen = [p[1] for p in got["604"]] + [got["cry"][1]]
        ok = (seen == [(LIFT_KIND, row, f) for f in floors] and got["cry"][2] == end
              and [b - a for a, b in zip(starts, starts[1:])] == [frames] * rides
              and got["start"] == [(s + 2, sound) for s in starts[:-1]]
              and got["stop"] == [s - 4 for s in starts[1:]] and got["arrived"] == [s - 2 for s in starts[1:]])
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} zone {zone}, {rides} ride(s): {got}", flush=True)
    got = rode(nds, 176, 8, 16, 1)
    ok = (got["cry"] is not None and got["604"][0][1] == (LIFT_KIND, 3, 1) and got["cry"][1] == (LIFT_KIND, 3, 1)
          and got["cry"][0] - got["604"][0][0] == 2 and not got["start"])
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} zone 176 from z 16, floor 1 of a one-way lift: {got}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
