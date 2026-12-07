#!/usr/bin/env python3
"""Checks the people's records in RAM against the zone's event file (docs/re/game-scripts.md, 685;
docs/re/field-movement.md): in a state on a route, every record in use after the player's whose local id (+0x08)
and tile (+0x58, +0x60) match a person of the event file that matches most of them holds that person's word 4 (the
movement code) at +0x14. Reads only. Prints one line, exits 1 if a matched record differs or fewer than five match.
usage: run.sh tools/harness/field_people.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
from check_events import EVENTS, read_events  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

STATE = ROOT / ".harness/states/grass-jit.dst"
FIRST, SIZE, MOST = 0x022A1A18, 0x128, 64


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    narc = Narc(rom.file({p: i for i, p in rom.names.items()}[EVENTS]))
    files = []
    for i in range(narc.count):
        try:
            files.append(read_events(narc.member(i)))
        except ValueError:
            files.append(None)
    nds = Nds(sys.argv[1])
    nds.load(str(STATE))
    nds.run(2)
    records = []
    for k in range(1, MOST):
        a = FIRST + SIZE * k
        if nds.u32(a) & 1:
            records.append((nds.u32(a + 0x08), nds.u32(a + 0x58), nds.u32(a + 0x60), nds.u32(a + 0x14)))

    def matched(f):
        people = [struct.unpack_from("<HHH", r, 0) + struct.unpack_from("<HH", r, 24) for r in f["people"]]
        return [(rec, p[2]) for rec in records for p in people if (p[0], p[3], p[4]) == rec[:3]]

    best = max((matched(f) for f in files if f and f["people"]), key=len)
    ok = len(best) >= 5 and all(rec[3] == word for rec, word in best)
    print(f"{'ok  ' if ok else 'FAIL'} record +0x14 is the event's word 4: {len(records)} records, {len(best)} matched: "
          f"{[(rec[0], rec[3], word) for rec, word in best]}", flush=True)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
