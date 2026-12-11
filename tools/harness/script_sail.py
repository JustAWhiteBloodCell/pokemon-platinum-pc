"""Command 573, a trip that moves the player to another zone (script-commands/500-599.md, Command 573), from the
house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to `573 K B C D E` and a cry,
after a warp (190) and a 60-frame count when the case names a place to start. Checked, each from a fresh load:
- kinds 0 and 1 from the house: the zone becomes C 229 frames after 573, the player is at tile (D, E) facing B when
  the cry comes, sound 0x6DC plays 27 frames in, and the game's error routine is not called;
- kind 3 at tile (44, 750) of zone 33, by the ship (the prop of model 0x22 the explainer named): the same, with the
  zone changed 909 frames in and sounds 0x6DD, 0x6DE and 0x6DC at 2, 397 and 707 frames;
- kind 3 at tile (40, 740) of zone 33, away from the ship, and kind 2 by the ship: the error routine is called, the
  zone and tile do not change, and the cry comes one frame after the error routine.
The frames from 573 to the cry are printed. The explainer named the routines. About 3 min.
usage: run.sh script_sail.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAIL, CRY, ERROR = 573, 76, 0x02022974
LOCATION = 0x0227F430  # the zone, a warp, x, z and the facing, five words
HARBOUR = 33
BY_SHIP, AWAY = (44, 750), (40, 740)
COUNT, START_FACING, WAIT = 3, 1, 60
# kind, facing, zone, x, z (the ROM's own uses), then where to start (none: the house), then:
# (the zone's frame after 573, the sounds) for a trip, or None for the error routine.
CASES = [
    ((0, 2, 33, 44, 750), None, (229, [(27, 0x6DC)])),
    ((1, 0, 165, 356, 246), None, (229, [(27, 0x6DC)])),
    ((3, 3, 288, 100, 502), BY_SHIP, (909, [(2, 0x6DD), (397, 0x6DE), (707, 0x6DC)])),
    ((3, 3, 288, 100, 502), AWAY, None),
    ((2, 3, 288, 100, 502), BY_SHIP, None),
]


def ran(nds: Nds, trip: tuple, start, frames: int = 1500) -> dict:
    kind, facing, zone, x, z = trip
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {"zones": []}, [0], []

    def on73(addr, size):
        if not done:
            done.append(1)
            warp = words(190, HARBOUR, 0, *start, START_FACING, COUNT, WAIT, 0x8004) if start else b""
            nds.write(nds.u32(nds.register("r0") + 8) + 2,
                      warp + words(SAIL) + bytes([kind, facing]) + words(zone, x, z, CRY, 1, 0, 2))

    def on573(addr, size):
        got["573"] = frame[0]
        got.pop("error", None)
        got["sounds"] = []

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, SAIL): on573,
             sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], struct.unpack("<5i", nds.read(LOCATION, 20)))),
             ERROR: lambda a, n: got.setdefault("error", frame[0]),
             sc.SOUND: lambda a, n: got["sounds"].append((frame[0] - got["573"], nds.register("r0")))
             if "573" in got else None}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(frames):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "573" in got:
            now = nds.u16(LOCATION)
            if not got["zones"] or got["zones"][-1][1] != now:
                got["zones"].append((f - got["573"], now))
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = 0
    for trip, start, expected in CASES:
        got = ran(nds, trip, start)
        kind, facing, zone, x, z = trip
        if "cry" not in got or "573" not in got:
            print(f"FAIL {trip}: the script did not go on: {got}")
            failed += 1
            continue
        cry, where = got["cry"]
        if expected is None:
            ok = ("error" in got and cry == got["error"] + 1 and len(got["zones"]) == 1)
            what = f"error routine at +{got.get('error', 0) - got['573']}, cry 1 frame after it, the zone kept"
        else:
            at, sounds = expected
            ok = ("error" not in got and got["zones"][1:] == [(at, zone)] and where[0] == zone
                  and where[2:] == (x, z, facing) and got["sounds"][:len(sounds)] == sounds)
            what = f"zone {zone} at +{at}, tile ({x}, {z}) facing {facing}, sounds {[(f, hex(s)) for f, s in sounds]}"
        print(f"{'ok  ' if ok else 'FAIL'} {trip} from {start or 'the house'}: {what}; cry at +{cry - got['573']}"
              + ("" if ok else f": {got}"))
        failed += not ok
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
