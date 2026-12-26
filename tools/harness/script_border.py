#!/usr/bin/env python3
"""A script's walk over a zone's border (field-movement.md, A script's walk over a border). From the house state of
script_commands.py, the test-bed script becomes a warp (190) to Route 201 (zone 342), a 120-frame count, 94s that walk
the player 6 tiles down into Twinleaf Town (411) and, by the case, a person 12 tiles left, then 95 and a cry. The
player's location, the zone, every person's record, two variables and the music are read each frame. Checked, frames
counted from the player's 94:
- the zone changes as the third step begins (34), when the player's record is still on the tile before;
- a frame later variable 0x4001 is cleared and 0x4021 kept, the type 2 level script runs (no type 4 or 3), and the
  old zone's people are gone but for those below; a frame after that the new zone's are all up;
- a person both zones list (id 3) and one 108 keeps (id 2) go on with their walk, and the script waits for it;
- the walk of a person only the old zone lists (id 2) goes on in whoever takes their record, and the script ends;
- the old music ends 123 frames after the change;
- with the player alone, the sign with the place's name slides in and out as on foot (place_sign.py), a frame sooner by
  this count.
Interpreter, about 3 min. usage: run.sh script_border.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import place_sign  # noqa: E402
import script_commands as sc  # noqa: E402
from audio_play import playing  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

LOCATION = 0x0227F430  # the zone, a warp, x, z and the facing, five words
LEVEL, CLEAR = 0x0203F5C0, 0x0203F1C4  # runs the zone's level script of type r1; the map load's clear
RECORDS, RECORD_SIZE, MOST_RECORDS = 0x022A1A18, 0x128, 64
WARP, COUNT, KEEP, MOVE, MOVES_OVER, CRY, END = 190, 3, 108, 94, 95, 76, 2
ROUTE, TOWN, START, FACING_DOWN, BORDER = 342, 411, (111, 861), 1, 864
PLAYER, BOTH, ROUTE_ONLY, TOWN_ONLY = 255, 3, 2, 4
WALK_DOWN, WALK_LEFT, LIST_END = 13, 14, 0xFE
PLAYER_TILES, PERSON_TILES = 6, 12
CLEARED, KEPT, MARK = 0x4001, 0x4021, 0x1234
FRAMES, MARKED = 760, 385  # the variables are written before the walk begins
ROWS = 1  # the level scripts polled each idle frame


def script(person: int | None, kept: bool) -> bytes:
    """The patch: the 94s name their lists by an offset from their own end."""
    head = words(WARP, ROUTE, 0, *START, FACING_DOWN, COUNT, 120, 0x8004)
    if kept:
        head += (words(KEEP, person) + bytes([1])) * 2  # twice, so that the lists stay on even bytes
    moves = [] if person is None else [(person, (WALK_LEFT, PERSON_TILES))]
    moves.append((PLAYER, (WALK_DOWN, PLAYER_TILES)))
    tail = words(MOVES_OVER, CRY, 1, 0, END)
    size = 8  # a 94 with its operands, and a list of one entry and its end
    lists = len(head) + size * len(moves) + len(tail)
    out, body = head, b""
    for i, (who, step) in enumerate(moves):
        out += struct.pack("<HHi", MOVE, who, lists + len(body) - len(head) - size * (i + 1))
        body += words(*step, LIST_END, 0)
    return out + tail + body


def people(nds: Nds) -> dict:
    """Each person's (zone, x, z) by local id, the player and those with no script left out."""
    out = {}
    for k in range(1, MOST_RECORDS):
        at = RECORDS + RECORD_SIZE * k
        status, _, who, zone = struct.unpack("<4I", nds.read(at, 16))
        x, _, z = struct.unpack("<3i", nds.read(at + 0x58, 12))
        if status & 1:
            out.setdefault(who, []).append((zone, x, z))
    return out


def ran(nds: Nds, person: int | None, kept: bool = False) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got, town, edge = [0], {"levels": [], "rows": [], "sign": []}, None, None

    def patch(addr, size):
        if "began" not in got:
            got["began"] = frame[0]
            nds.write(nds.u32(nds.register("r0") + 8) + 2, script(person, kept))

    hooks = {sc.handler(nds, 73): patch,
             sc.handler(nds, MOVE): lambda a, n: got.update(walk=frame[0]) if "began" in got else None,
             LEVEL: lambda a, n: got["levels"].append((frame[0], nds.register("r1"))),
             CLEAR: lambda a, n: got.update(clear=frame[0]),
             sc.CRY: lambda a, n: got.setdefault("cry", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    nds.run(4)
    nds.hold()
    for f in range(FRAMES):
        frame[0] = f
        nds.run(1, render=1) if person is None and f > MARKED else nds.run(1)
        if town is None and f > MARKED and nds.u16(LOCATION) == TOWN:
            town = f
        if person is None and town is not None and edge != (edge := place_sign.lower_edge(nds.screens())):
            got["sign"].append((f - town, edge))
        if f == MARKED:
            for v in (CLEARED, KEPT):
                nds.w16(sc.variable(v), MARK)
        if f > MARKED:
            got["rows"].append((f, nds.u16(LOCATION), nds.u16(LOCATION + 12), nds.u32(sc.PLAYER_RECORD + 0x60),
                                nds.u16(sc.variable(CLEARED)), nds.u16(sc.variable(KEPT)), people(nds),
                                {s for s, _ in playing(nds) if 1000 <= s < 1200}))
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = 0
    cases = [("the player alone", None, False), ("a person both zones list", BOTH, False),
             ("a person 108 keeps", ROUTE_ONLY, True), ("a person of the old zone only", ROUTE_ONLY, False)]
    for name, person, kept in cases:
        got = ran(nds, person, kept)
        walk, rows = got.get("walk"), {r[0]: r[1:] for r in got["rows"]}
        at = next((f for f, r in rows.items() if r[0] == TOWN), None)
        if walk is None or at is None or "cry" not in got:
            print(f"FAIL {name}: {got.get('walk')}, {at}, {got.get('cry')}", flush=True)
            failed += 1
            continue
        old_music = rows[at][6]
        faded = next((f for f in sorted(rows) if f > at and not rows[f][6] & old_music), 0) - at
        _, tile, record, *_ = rows[at]
        last = rows[max(rows)][5]
        checks = {
            "the zone as the step begins": (at - walk, tile, record) == (34, BORDER, BORDER - 1),
            "the clear, a frame later": got["clear"] == at + 1 and rows[at][3:5] == (MARK, MARK)
            and rows[at + 1][3:5] == (0, MARK),
            "level script 2 alone": [(f - at, t) for f, t in got["levels"] if f >= at and t != ROWS] == [(1, 2)],
            "the new people": TOWN_ONLY in rows[at + 1][5] and rows[at][5][TOWN_ONLY][0][0] == ROUTE,
            "the music": faded == 123,
        }
        if person is None:
            checks["the place's name"] = got["sign"] == [(f - 1, row) for f, row in place_sign.IN + place_sign.OUT]
        else:
            home = rows[walk][5][person][0]
            ends = [p for p in last.get(person, []) if p[1:] == (home[1] - PERSON_TILES, home[2])]
            stays = kept or person == BOTH
            checks["the person's walk"] = bool(ends) == stays
            checks["the script waits"] = got["cry"] - walk > 16 * (PERSON_TILES - 1)
        for what, ok in checks.items():
            failed += not ok
            print(f"{'ok  ' if ok else 'FAIL'} {name}: {what}", flush=True)
        print(f"     zone at +{at - walk}, cry at +{got['cry'] - walk}, music over {faded} after the zone", flush=True)
    nds.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
