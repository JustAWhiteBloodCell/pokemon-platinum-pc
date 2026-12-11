"""Step triggers (events.md, Triggers), on Iron Island's lift: zone 291's trigger at (11, 23) runs script 2 (604, then
the end) while variable 0x4000 is 0. Set up as script_lift_ride.py does: as the test-bed script's 73 starts, the
script after it is rewritten to a warp (190) into zone 291 and a cry, and once the cry has come the player walks with
the pad. Logged by frame from the walk's first held frame: the player's tile (+0x58, +0x60 of the player's record)
and each 604. Checked:
- from (11, 22) with down held, the variable 0: the tile becomes (11, 23) on frame 16, the 604 runs on frame 18, and
  the player stays on the tile with down still held;
- the same with the variable set to 1 before the walk: no 604, and the player walks on to (11, 24) on frame 32;
- arriving on (11, 23) by the warp and standing: no 604;
- a script's movement list (94, one step down, then 95) taking the player onto the tile: no 604, during the script
  or after it;
- running (346 first, B held) from (11, 20): the tile on frame 24 and the 604 on 26; on the bike (200 1): 17 and 19;
- the warps under triggers of zones 203, 284 and 494 ((28, 86), (41, 53), (8, 13)), down onto them: with the
  variable 0 the warp leads to zone 347, 350 or 497; with it 1 the field starts the trigger's script (0x0203E880, the
  explainer's reading) on frame 17 and the player stays on the warp's tile in the zone.
About 2 min. usage: run.sh field_trigger.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BLOCK0 = 0x0227E1B0
VARIABLE = 0x4000
ZONE, X, Z = 291, 11, 23
RIDE = 604
WALK_FRAMES = 120


def variable_at(v: int) -> int:
    return BLOCK0 + 0xDAC + 2 * (v - 0x4000)


def walked(nds: Nds, start_z: int, value: int, hold: tuple[str, ...], bike: bool = False) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, cried, rides = [0], [], []

    def on73(addr, size):
        on = struct.pack("<HB", 200, 1) if bike else words(346)  # 200 1: on the bike; 346: the running shoes
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, ZONE, 0, X, start_z, 1) + on + words(76, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, RIDE): lambda a, n: rides.append(frame[0]),
             sc.CRY: lambda a, n: cried.append(frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    f = 0
    while not cried and f < 1200:
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        f += 1
    nds.run(60)
    nds.write(variable_at(VARIABLE), value.to_bytes(2, "little"))
    tiles = []
    if hold:
        nds.hold(*hold)
    for f in range(WALK_FRAMES):
        frame[0] = f
        nds.run(1)
        tile = (nds.u32(sc.PLAYER_RECORD + 0x58), nds.u32(sc.PLAYER_RECORD + 0x60))
        if not tiles or tiles[-1][1] != tile:
            tiles.append((f, tile))
    nds.hold()
    for a in hooks:
        nds.hook("exec", a, None)
    return {"cried": bool(cried), "tiles": tiles, "604": rides}


def moved_on(nds: Nds) -> dict:
    """A script walks the player from (11, 22) onto the tile (94, action 13 once), waits for it (95) and ends: the
    frames of the 604, if any, and of the cry before the end, counted from the 73."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, cried, rides = [0], [], []
    walk_down = struct.pack("<HH", 13, 1) + struct.pack("<HH", 0xFE, 0)

    def on73(addr, size):
        at = nds.u32(nds.register("r0") + 8)
        # 94's list is 10 bytes after its end: 95 (2), 76 25 0 (6) and 2 (2).
        nds.write(at + 2, words(190, ZONE, 0, X, Z - 1, 1) + struct.pack("<HHi", 94, 0xFF, 10)
                  + words(95, 76, 25, 0, 2) + walk_down)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, RIDE): lambda a, n: rides.append(frame[0]),
             sc.CRY: lambda a, n: cried.append(frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(1500):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if cried and f > cried[0] + 200:
            break
    tile = (nds.u32(sc.PLAYER_RECORD + 0x58), nds.u32(sc.PLAYER_RECORD + 0x60))
    for a in hooks:
        nds.hook("exec", a, None)
    return {"cried": cried[:1], "604": rides, "tile": tile}


SCRIPT_START = 0x0203E880  # the field's start of a script with no person (the explainer's reading)
RECORD0 = BLOCK0 + 0x1280  # save section 6's location record 0: the zone first


def onto_warp(nds: Nds, zone: int, tile: tuple[int, int], variable: int, value: int, side: tuple[int, int, str]):
    """From the tile beside `tile` on `side` (dx, dz, the key toward it), with `variable` set to `value`: the frames
    of each script started with no person, and the zone and tile 120 frames on."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, cried, started = [0], [], []
    dx, dz, key = side
    facing = {"up": 0, "down": 1, "left": 2, "right": 3}[key]

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2,
                  words(190, zone, 0, tile[0] - dx, tile[1] - dz, facing, 76, 25, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: cried.append(frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    f = 0
    while not cried and f < 1200:
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        f += 1
    nds.run(60)
    nds.write(variable_at(variable), value.to_bytes(2, "little"))
    nds.hook("exec", SCRIPT_START, lambda a, n: started.append(frame[0]))
    nds.hold(key)
    for f in range(120):
        frame[0] = f
        nds.run(1)
    nds.hold()
    for a in [*hooks, SCRIPT_START]:
        nds.hook("exec", a, None)
    return {"started": started, "zone": nds.u32(RECORD0),
            "tile": (nds.u32(sc.PLAYER_RECORD + 0x58), nds.u32(sc.PLAYER_RECORD + 0x60))}


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    bad = 0

    def check(name, ok, got):
        nonlocal bad
        bad += 0 if ok else 1
        print(("ok   " if ok else "FAIL ") + name + ": " + repr(got), flush=True)

    got = walked(nds, Z - 1, 0, ("down",))
    check("down onto it, variable 0", got["tiles"] == [(0, (X, Z - 1)), (16, (X, Z))] and got["604"] == [18], got)
    got = walked(nds, Z - 1, 1, ("down",))
    check("down onto it, variable 1",
          got["tiles"] == [(0, (X, Z - 1)), (16, (X, Z)), (32, (X, Z + 1))] and not got["604"], got)
    got = walked(nds, Z, 0, ())
    check("arrived on it by the warp", got["cried"] and got["tiles"] == [(0, (X, Z))] and not got["604"], got)
    got = walked(nds, Z - 3, 0, ("down", "b"))
    check("running onto it", got["tiles"][-1] == (24, (X, Z)) and got["604"] == [26], got)
    got = walked(nds, Z - 3, 0, ("down",), bike=True)
    check("on the bike onto it", got["tiles"][-1] == (17, (X, Z)) and got["604"] == [19], got)
    for zone, tile, variable, other in ((203, (28, 86), 0x40B1, 347), (284, (41, 53), 0x4091, 350),
                                        (494, (8, 13), 0x410D, 497)):
        got = onto_warp(nds, zone, tile, variable, 0, (0, 1, "down"))
        check(f"zone {zone}'s warp, variable 0", got["zone"] == other and not got["started"], got)
        got = onto_warp(nds, zone, tile, variable, 1, (0, 1, "down"))
        check(f"zone {zone}'s warp under its trigger, variable 1",
              got["zone"] == zone and got["tile"] == tile and got["started"] == [17], got)
    got = moved_on(nds)
    check("moved on by a script", got["cried"] and got["tile"] == (X, Z) and not got["604"], got)
    print("all ok" if bad == 0 else f"{bad} failed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
