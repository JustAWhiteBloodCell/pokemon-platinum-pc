#!/usr/bin/env python3
"""The people of a zone's own list (field-movement.md, Listed people; script-commands/700-799.md, Commands 785 and
786), from
the house state of script_commands.py: the test-bed script after 73 is rewritten to set variable 0x4055 (40), warp to
the zone (190), count 60 frames (3), run the case's commands and cry. At the cry, every person record in use (from
0x022A1A18, 0x128 bytes each, bit 0 of the flag word) with a local id of 128 or more is read: id (+8), facing (+0x28),
tile x, y and z (+0x58, +0x5C, +0x60). Each case predicts these from overlay 9's table at 0x02252EB4, as
sim::RomSource reads it: zone 579's kind-2 records 128-130 are up and its kind-6 records 131-133 are not, `785 131`
puts 131 at its record's tile, and zone 580's two records for 134 (kind 3, values 6 and 7) follow 0x4055. About 1 min.
usage: run.sh field_listed_people.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

RECORDS, RECORD_SIZE, MOST_RECORDS = 0x022A1A18, 0x128, 48
FIRST_LISTED = 128
SET, WARP, COUNT, CRY, ADD = 40, 190, 3, 76, 785
PROGRESS = 0x4055


def people(nds: Nds) -> dict:
    out = {}
    for k in range(MOST_RECORDS):
        r = RECORDS + RECORD_SIZE * k
        if nds.u32(r) & 1 and nds.u32(r + 8) >= FIRST_LISTED and k:
            out[nds.u32(r + 8)] = (nds.u32(r + 0x58), nds.u32(r + 0x5C), nds.u32(r + 0x60), nds.u32(r + 0x28))
    return out


def ran(nds: Nds, zone: int, progress: int, commands: bytes) -> dict | None:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, done = {}, []

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(SET, PROGRESS, progress) + words(WARP, zone, 0, 0, 0, 1)
                      + words(COUNT, 60, 0x8004) + commands + words(CRY, 1, 0, 2) + words(2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("cry", people(nds))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(400):
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got.get("cry")


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    # (name, zone, 0x4055, commands, {id: (x, z, facing)} that must be up, ids that must not be)
    cases = [("579 load", 579, 0, b"", {128: (75, 68, 0), 129: (98, 67, 0), 130: (86, 56, 0)}, {131, 132, 133}),
             ("579 785 131", 579, 0, words(ADD, 131), {131: (86, 58, 0)}, {132, 133}),
             ("580 0x4055=6", 580, 6, b"", {134: (85, 80, 0)}, set()),
             ("580 0x4055=7", 580, 7, b"", {134: (84, 84, 3)}, set())]
    for name, zone, progress, commands, up, down in cases:
        got = ran(nds, zone, progress, commands)
        if got is None:
            print(f"FAIL {name}: no cry", flush=True)
            failed += 1
            continue
        ok = all(i in got and (got[i][0], got[i][2], got[i][3]) == want for i, want in up.items()) and not (down & got.keys())
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: " + ", ".join(f"{i} {got[i]}" for i in sorted(got)), flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
