"""Command 368, the Pastoria Gym's switches (script-commands/300-399.md, Command 368), from the house state of script_commands.py:
as the test-bed script's 73 starts, the script after 73 is rewritten to a warp (190) to the gym, zone 122, onto a tile,
then 368 once or twice, a cry and 2. The gym's level script runs 367 on entry, so the level starts at 1. Logged by
frame: each 368 with the level byte (save section 10 + 0x704) as it starts, the tile the game searches for a switch
(the rectangle at r3 of the search, 0x02055208), sound 1626 starting and stopping, and the cry with the level byte.
Checked:
- the tile searched is the player's own: on (9, 15), which has no switch, the cry comes 2 frames after the 368 and
  the level stays 1;
- on the switch of model 0xF1 (9, 14) the level becomes 0, of 0xF0 (17, 9) 1 and of 0xEF (3, 6) 2; the frames from
  the 368 to the cry are 96 from level 1 to 0 or 2, 30 from 1 to 1, and 34 for a second press at 0 or 2;
- sound 1626 starts 2 frames after each 368 and stops 2 frames before the cry, but not from 1 to 1.
About 1 min. usage: run.sh script_water_switch.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
GYM, SWITCH = 122, 368
SOUND, STOP, FIND = 0x02005748, 0x020057A4, 0x02055208
WATER_SOUND = 1626
TILE = 0x10000  # a tile in the search's rectangle, 20.12 fixed point
FRAMES = 800


def pressed(nds: Nds, x: int, z: int, presses: int) -> dict:
    """On (x, z) after the warp, `presses` 368s: the frames and level bytes of each 368, the searched tiles, the sound's
    starts and stops, and the cry's frame and level byte."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    block = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * 10) + 0x700
    frame = [0]
    got = {"368": [], "tile": [], "start": [], "stop": [], "cry": None}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, GYM, 0, x, z, 0, *[SWITCH] * presses, 76, 25, 0, 2))

    def find(addr, size):
        rect = nds.read(nds.register("r3"), 8)
        got["tile"].append((int.from_bytes(rect[:4], "little") // TILE, int.from_bytes(rect[4:], "little") // TILE))

    def sound(addr, size):
        if nds.register("r0") == WATER_SOUND:
            got["start"].append(frame[0])

    def stop(addr, size):
        if nds.register("r0") == WATER_SOUND:
            got["stop"].append(frame[0])

    def cry(addr, size):
        if got["cry"] is None:
            got["cry"] = (frame[0], nds.read(block + 4, 1)[0])

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, SWITCH): lambda a, n: got["368"].append(
        (frame[0], nds.read(block + 4, 1)[0])), FIND: find, SOUND: sound, STOP: stop, sc.CRY: cry}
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

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    got = pressed(nds, 9, 15, 1)
    check("no switch on (9, 15)", got["tile"] == [(9, 15)] and got["cry"] == (got["368"][0][0] + 2, 1)
          and not got["start"], got)
    for (x, z), presses, levels, waits in (((9, 14), 2, (1, 0, 0), (96, 34)), ((3, 6), 2, (1, 2, 2), (96, 34)),
                                           ((17, 9), 1, (1, 1), (30,))):
        got = pressed(nds, x, z, presses)
        starts = [p[0] for p in got["368"]] + [got["cry"][0] if got["cry"] else None]
        moved = [w != 30 for w in waits]
        ok = (got["tile"] == [(x, z)] * presses and [p[1] for p in got["368"]] + [got["cry"][1]] == list(levels)
              and [b - a for a, b in zip(starts, starts[1:])] == list(waits)
              and got["start"] == [s + 2 for s in starts[:-1]]
              and got["stop"] == [b - 2 for b, m in zip(starts[1:], moved) if m])
        check(f"{presses} on ({x}, {z})", ok, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
