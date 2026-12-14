"""The Distortion World's first lift, 573 to 574 (docs/re/distortion-world.md, Lifts), entered as Spear Pillar's 221
leaves for it.

From the house state of script_commands.py, as the test-bed script's 73 starts, variable 0x40C3 is set to 2 and flag
0x29E set, as 221's scene leaves them, and the script is rewritten to 221's own tail: a fade out, 800, 161 (the field
made again), 808 1, 190 into zone 573 at (40, 53) beside its lift id 0 at (40, 289, 54), facing down, a fade in, and
2. A is tapped for 573's scene with Cynthia, then the player steps right if the scene moved it, and down onto the lift.
Logged on the frames they change: the zone, the player's tile x, y word / 2, tile z and height (+0x74 in tiles).
Checked:
- the field is in zone 573 with person 0x81 (Giratina's shadow) in the object list;
- the step ends on the lift's tile;
- the height then drops 0.25 tile on every other frame, 128 times, to 257; the 66th and 71st come a frame late, as
  574 loads;
- the current zone is 574 from the frame after the 65th drop, and the y word stays 289 until the last.
The lifts' objects (id 0xFD) hold the space's own tiles, as the player's record and the warp do.
About 3 min. usage: run.sh distortion_lift.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ZONE = 0x0227F430
OVERLAY_STEP, RESTART, FORMS, WARP, END, FADE, FADE_WAIT = 800, 161, 808, 190, 2, 188, 189
ENTRY_VAR, ENTRY_VALUE, ENTRY_FLAG = 0x40C3, 2, 0x29E
FIRST, NEXT = 573, 574
LIFT = (40, 289, 54)
BESIDE = (LIFT[0], LIFT[2] - 1)  # the records hold the space's own tiles, as the warp gives them
FACING_DOWN, SHADOW = 1, 0x81
SIZE, COUNT, ID = 0x128, 48, 0x8
TILE_X, Y_WORD, TILE_Z, HEIGHT = 0x64, 0x68, 0x6C, 0x74
FRAMES = 6000
WAIT, HOLD = 30, 16
LIFT_MOVE, DROP, DROP_EVERY, ZONE_DROP = 32, 0.25, 2, 65
TALK = 3000  # frames of A taps for 573's scene with Cynthia


def record(nds: Nds) -> tuple:
    p = sc.PLAYER_RECORD
    return (nds.u16(ZONE), nds.u32(p + TILE_X), nds.u32(p + Y_WORD) // 2, nds.u32(p + TILE_Z),
            struct.unpack("<i", nds.read(p + HEIGHT, 4))[0] / 4096 / 16)


def ids(nds: Nds) -> list[int]:
    return [nds.u32(sc.PLAYER_RECORD + SIZE * k + ID) for k in range(COUNT) if nds.u32(sc.PLAYER_RECORD + SIZE * k) & 1]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done = []

    def on73(addr, n):
        if not done:
            done.append(1)
            nds.write(sc.variable(ENTRY_VAR), struct.pack("<H", ENTRY_VALUE))
            sc.set_flag(ENTRY_FLAG)(nds)
            tail = (words(FADE, 6, 1, 0, 0, FADE_WAIT, OVERLAY_STEP, RESTART, FORMS, 1, WARP, FIRST, 0, *BESIDE,
                          FACING_DOWN) + words(FADE, 6, 1, 1, 0, FADE_WAIT))
            nds.write(nds.u32(nds.register("r0") + 8) + 2, tail + words(END))

    hook = sc.handler(nds, 73)
    nds.hook("exec", hook, on73)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    talked, people, arrived, pressed = 0, None, None, None
    log = []
    for f in range(FRAMES):
        if people is None and record(nds)[0] == FIRST:
            if f % 8 < 2:
                nds.hold("a")
            else:
                nds.hold()
            talked += record(nds)[2] != 0
        if people is None and talked >= TALK:
            people, arrived = ids(nds), record(nds)
            moves = ["right"] * (BESIDE[0] - arrived[1]) + ["down"]
            start = f
        if people is not None and moves and f - start >= WAIT:
            nds.hold(moves[0])
            if f - start == WAIT and len(moves) == 1:
                pressed = f
            if f - start >= WAIT + HOLD:
                nds.hold()
                moves.pop(0)
                start = f
        nds.run(1)
        now = record(nds)
        if not log or now != log[-1][1]:
            log.append((f, now))
        if now[0] == NEXT and now[2] == LIFT[1] - LIFT_MOVE:
            break
    nds.hook("exec", hook, None)
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print("ok  " if ok else "FAIL", name + ":", got, flush=True)

    check("in 573 with person 0x81", arrived is not None and SHADOW in (people or []), (arrived, people))
    ride, height = [], LIFT[1]
    for f, r in log:
        if pressed and f > pressed and r[4] < height:
            ride.append((f, r))
            height = r[4]
    check("the step ends on the lift's tile", any(r[1:4:2] == (LIFT[0], LIFT[2]) for _, r in log), log[-1])
    if not ride:
        print("FAIL no ride")
        return 1
    drops = [b[0] - a[0] for (a, b) in zip(ride, ride[1:])]
    heights = [r[4] for _, r in ride]
    late = [i + 1 for i, d in enumerate(drops) if d != DROP_EVERY]
    check("the height drops 0.25 a tile every other frame, 128 times, a frame late twice as 574 loads",
          late == [ZONE_DROP, ZONE_DROP + 5] and all(drops[i - 1] == DROP_EVERY + 1 for i in late) and
          len(ride) == LIFT_MOVE / DROP and
          all(abs(a - b - DROP) < 1e-6 for a, b in zip(heights, heights[1:])), (len(ride), late))
    switched = next(f for f, r in log if r[0] == NEXT)
    check("the zone is 574 from the frame after the 65th drop", switched == ride[ZONE_DROP - 1][0] + 1,
          (switched, ride[ZONE_DROP - 1]))
    check("the y word is 257 only at the end", [r[2] for _, r in ride[:-1]] == [LIFT[1]] * (len(ride) - 1)
          and ride[-1][1][2] == LIFT[1] - LIFT_MOVE, ride[-1])
    print(f"down pressed at {pressed}; first drop {ride[0][0] - pressed} frames later; zone at "
          f"{switched - pressed}; end at {ride[-1][0] - pressed}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
