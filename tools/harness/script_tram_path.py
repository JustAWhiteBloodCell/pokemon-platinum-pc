"""Where the Great Marsh tram and the player aboard are in each frame of command 527's ride
(script-commands/500-599.md, Command 527), on script_tram_ride.py's test-bed: a warp into zone 504, a ride alone to
the starting stop when it is not 2, then the ride. Checked for each of the six rides, alone (mode 3) and with the player
aboard (mode 4), from the matrices of the models drawn and the player's record:
- the positions the tram takes, in order, are the ones `alone` and `aboard` below give;
- with mode 4 the player ends 8 units north of the tram's stop, in the middle of a tile.
Printed: the frames after 527 of the first and the last move, of the script's going on, and the sounds.
About 6 min. usage: run.sh script_tram_path.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402
from script_tram import STARTING_STOP  # noqa: E402
from script_tram_ride import ALONE, CRY, RIDE, X, ZONE  # noqa: E402

ABOARD = 4
ROWS = (40, 82, 108)  # the stops, in tiles of z
TILE, ONE = 16, 4096
MATRIX = 0x021C5B6C  # the place given to the 3D library for the next model: x, y, z in 1/4096
TRAM_X = 1056
RIDES = ((2, 1, 1), (2, 0, 0), (1, 2, 2), (1, 0, 0), (0, 1, 1), (0, 2, 2))  # from, the stop asked for, the new stop


def alone(start: int, end: int) -> list[float]:
    """The tram's z after each update: the speed by the distance left. Going south it brakes 8 units sooner."""
    z, way, got = start, 1 if end > start else -1, []
    while z != end:
        left = abs(end - z) - (8 if way > 0 else 0)
        z += way * next(speed for over, speed in ((104, 8), (72, 4), (40, 2), (24, 1), (-8, 0.5)) if left > over)
        got.append(z)
    return got


def aboard(start: int, end: int) -> list[float]:
    """The same with the player: a speed a tile, by the tiles to the nearer end of the ride."""
    z, way, got = start, 1 if end > start else -1, []
    tiles = abs(end - start) // TILE
    for tile in range(tiles):
        speed = (0.5, 1, 2, 2, 4, 4, 8)[min(tile, tiles - 1 - tile, 6)]
        for _ in range(int(TILE / speed)):
            z += way * speed
            got.append(z)
    return got


def ran(nds: Nds, stop: int, d: int, mode: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, done, got = [0], [], {"tram": [], "sounds": []}

    def on73(addr, size):
        if not done:
            done.append(1)
            first = b"" if stop == STARTING_STOP else words(40, 0x8006, stop, RIDE, 0x8006, ALONE)
            nds.write(nds.u32(nds.register("r0") + 8) + 2,
                      words(190, ZONE, 0, X, ROWS[stop] - 1, 1, 3, 60, 0x8004) + first +
                      words(40, 0x8005, d, RIDE, 0x8005, mode) + words(CRY, 1, 0, 2))

    def on527(addr, size):
        got.update({"527": frame[0], "tram": [], "sounds": []})

    def drawn(addr, size):
        x, _, z = struct.unpack("<3i", nds.read(MATRIX, 12))
        if "527" in got and x == TRAM_X * ONE and (not got["tram"] or got["tram"][-1][1] != z / ONE):
            got["tram"].append((frame[0] - got["527"], z / ONE))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, RIDE): on527,
             sc.CRY: lambda a, n: got.setdefault("cry", frame[0]),
             sc.SOUND: lambda a, n: got["sounds"].append((frame[0] - got.get("527", 0), hex(nds.register("r0"))))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hook("write", MATRIX + 20, drawn)
    nds.hold("a")
    for f in range(3000):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    nds.hook("write", MATRIX + 20, None)
    got["player"] = struct.unpack("<3i", nds.read(sc.PLAYER_RECORD + 0x70, 12))[2] / ONE
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for mode, path in ((ALONE, alone), (ABOARD, aboard)):
        for stop, d, new in RIDES:
            got = ran(nds, stop, d, mode)
            want = path(ROWS[stop] * TILE, ROWS[new] * TILE)
            seen = got["tram"][1:]
            wrong = [(f, a, b) for (f, a), b in zip(seen, want) if a != b]
            ok = len(seen) == len(want) and not wrong and "cry" in got
            ok = ok and (mode == ALONE or got["player"] == ROWS[new] * TILE - 8)
            failed += not ok
            ends = (seen[0][0], seen[-1][0]) if seen else None
            print(f"{'ok  ' if ok else 'FAIL'} {stop} to {new} mode {mode}: {len(seen)} of {len(want)} moves, frames "
                  f"{ends}, on at {got.get('cry', 0) - got.get('527', 0)}, player {got['player']}, sounds "
                  f"{got['sounds']}{f', first wrong {wrong[0]}' if wrong else ''}", flush=True)
    nds.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
