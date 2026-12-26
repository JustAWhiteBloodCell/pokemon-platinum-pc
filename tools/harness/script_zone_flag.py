#!/usr/bin/env python3
"""Whether a flag hides a person whose event has script 0xFFFF (field-movement.md, People named by id). Word 8 of such
an event is a zone's number where others have an event flag. From the house state of script_commands.py, the test-bed
script after 73 sets one flag (30), warps (190) to Route 201 (zone 342) or Twinleaf Town (411), counts 60 frames and
cries; at the cry the ids of the people up are read, with status bit 0x02000000 of those with no script.

Checked: flag 370, the event flag of Route 201's id 2, hides that person; flags 342, 411 and 418, the numbers in word 8
of the people with no script there, hide no one. Prints one line a case, exits 1 if any differs. About 1 min.
usage: run.sh tools/harness/script_zone_flag.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

RECORDS, RECORD_SIZE, MOST_RECORDS = 0x022A1A18, 0x128, 48
IN_USE, NO_SCRIPT = 0x1, 0x02000000
ROUTE_201, TWINLEAF = 342, 411
AT = {ROUTE_201: (113, 860), TWINLEAF: (113, 870)}
SET_FLAG, WARP, COUNT, CRY, END = 30, 190, 3, 76, 2
MOST_FRAMES = 600


def people(nds: Nds, zone: int, flag: int | None) -> set[tuple[int, bool]]:
    """The (id, has no script) of everyone up in `zone`, entered with `flag` set."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    done, got = [], set()

    def on73(addr, size):
        if not done:
            done.append(1)
            first = words(SET_FLAG, flag) if flag is not None else b""
            nds.write(nds.u32(nds.register("r0") + 8) + 2,
                      first + words(WARP, zone, 0, *AT[zone], 1, COUNT, 60, 0x8004, CRY, 1, 0, END))

    def on_cry(addr, size):
        for k in range(MOST_RECORDS):
            r = RECORDS + RECORD_SIZE * k
            status = nds.u32(r)
            if status & IN_USE:
                got.add((nds.u32(r + 8), bool(status & NO_SCRIPT)))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: on_cry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(MOST_FRAMES):
        if f == 4:
            nds.hold()
        nds.run(1)
        if got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    bad = 0
    clear = {z: people(nds, z, None) for z in AT}
    for zone, flag, hides in ((ROUTE_201, 370, {(2, False)}), (ROUTE_201, 411, set()), (ROUTE_201, 418, set()),
                              (TWINLEAF, 342, set())):
        got = people(nds, zone, flag)
        ok = any(none for _, none in clear[zone]) and got == clear[zone] - hides and hides <= clear[zone]
        bad += not ok
        print(f"\n{'ok ' if ok else 'BAD'} zone {zone}, flag {flag} set: hidden {sorted(clear[zone] - got)}", flush=True)
    nds.close()
    return bad > 0


if __name__ == "__main__":
    sys.exit(main())
