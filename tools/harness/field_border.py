#!/usr/bin/env python3
"""A step of the pad over a zone's border (field-movement.md, A step over a border). From the house state of
script_commands.py, warped to Twinleaf Town (zone 411) or Route 201 (342), the player walks over the border between
them: on foot, running and on the Bicycle north, on foot south, and with the pad let go as the zone changes. Each
frame the player's location, their record, their place, two variables, the people, the weather, the music and the draws
of the field generator are read.
Checked, frames counted from the zone's change: the step begins the frame before and the player moves on at 4, so 3
frames are lost; the clear and the type 2 level script come at 1, the new zone's people are up at 2 and have their
first update at 5; the next step begins 3 frames later than another's.
Interpreter, about 3 min. usage: run.sh field_border.py ROM [CASE: every change is printed]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_snow_ice as ice  # noqa: E402
import script_commands as sc  # noqa: E402
from audio_play import playing  # noqa: E402
from nds import RNG_LCG, Nds  # noqa: E402
from script_border import CLEAR, CLEARED, KEPT, LEVEL, LOCATION, MARK, MOST_RECORDS, RECORDS, RECORD_SIZE  # noqa: E402

ROUTE, TOWN, X, BORDER = 342, 411, 112, 864  # the town's first row
DRAW = 0x0201D2E8
FRAMES, SHOW = 220, 60
STEP = {"walk north": 16, "walk south": 16, "run north": 8, "ride north": 6, "let go": None}  # frames of a tile
LOST = 3
CASES = [("walk north", TOWN, BORDER + 2, "up", {}, False), ("walk south", ROUTE, BORDER - 3, "down", {}, False),
         ("run north", TOWN, BORDER + 2, "up", {"shoes": True}, False),
         ("ride north", TOWN, BORDER + 2, "up", {"bike": True}, False),
         ("let go", TOWN, BORDER + 2, "up", {}, True)]


def people(nds: Nds) -> tuple:
    """(id, zone, x, z) of each person's record but the player's."""
    out = []
    for k in range(1, MOST_RECORDS):
        at = RECORDS + RECORD_SIZE * k
        status, _, who, zone = struct.unpack("<4I", nds.read(at, 16))
        x, _, z = struct.unpack("<3i", nds.read(at + 0x58, 12))
        if status & 1:
            out.append((who, zone, x, z))
    return tuple(sorted(out))


def crossed(nds: Nds, zone: int, z: int, way: str, how: dict, let_go: bool) -> list[tuple]:
    """Each change, as (frame from the zone's, what, value)."""
    ice.start(nds, zone, X, z, **how)
    for v in (CLEARED, KEPT):
        nds.w16(sc.variable(v), MARK)
    frame, log, last, change = [0], [], {}, None
    hooks = {LEVEL: lambda a, n: nds.register("r1") != 1 and log.append((frame[0], "level script", nds.register("r1"))),
             CLEAR: lambda a, n: log.append((frame[0], "clear", "")),
             DRAW: lambda a, n: log.append((frame[0], "draw", ""))}
    for a, f in hooks.items():
        nds.hook("exec", a, f, 2)
    nds.hold(way, *(["b"] if how.get("shoes") else []))
    for f in range(FRAMES):
        frame[0] = f
        nds.run(1)
        player = struct.unpack("<6i", nds.read(sc.PLAYER_RECORD + 0x58, 24))
        seen = {"zone": nds.u16(LOCATION), "location": (nds.u16(LOCATION + 8), nds.u16(LOCATION + 12)),
                "record": (player[0], player[2]), "before": (player[3], player[5]),
                "drawn z": struct.unpack("<3i", nds.read(sc.PLAYER_RECORD + 0x70, 12))[2],
                "variables": (nds.u16(sc.variable(CLEARED)), nds.u16(sc.variable(KEPT))), "people": people(nds),
                "music": tuple(sorted(s for s, _ in playing(nds) if 1000 <= s < 1200))}
        for what, value in seen.items():
            if last.get(what) != value:
                log.append((f, what, value))
        if change is None and last and seen["zone"] != last["zone"]:
            change = f
            if let_go:
                nds.hold()
        last = seen
        if change is not None and f >= change + SHOW:
            break
    nds.hold()
    for a in hooks:
        nds.hook("exec", a, None)
    return [(f - (change or 0), *rest) for f, *rest in log]


def checks(name: str, log: list[tuple]) -> dict:
    def frames(what: str) -> list[int]:
        return [f for f, kind, _ in log if kind == what]
    change = next(v for f, kind, v in log if kind == "zone" and f == 0)
    up = [f for f, kind, v in log if kind == "people" and f > 0 and all(zone == change for _, zone, _, _ in v)]
    moved = frames("drawn z")
    return {
        "the step begins the frame before": -1 in frames("before"),
        "the clear and the entry script at 1": frames("clear") == [1] == frames("level script"),
        "the people are up at 2": bool(up) and up[0] == 2,
        "3 frames are lost": -1 in moved and next(f for f in moved if f > 0) == 1 + LOST,
        "the next step begins so much later": [f for f in frames("before") if f > 0][:1]
        == ([STEP[name] + LOST - 1] if STEP[name] else []),
    }


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    wanted, failed = sys.argv[2:], 0
    for name, *case in CASES:
        if wanted and name not in wanted:
            continue
        print(f"== {name}", flush=True)
        log = crossed(nds, *case)
        for row in log if wanted else []:
            print("  ", *row, flush=True)
        for what, ok in checks(name, log).items():
            failed += not ok
            print("ok  " if ok else "FAIL", what, flush=True)
    nds.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
