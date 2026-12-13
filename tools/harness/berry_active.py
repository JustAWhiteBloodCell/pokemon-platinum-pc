"""Which berry patches a map load makes active (docs/design/berries.md, State), from the house state of
script_commands.py, a new game whose patches are all inactive (record + 0xD 0): as the test-bed script's 73 starts,
the script after 73 is rewritten to `190 zone 0 x z 0` and a cry, so the player warps into a zone with patches (people
of look 100, their parameter the patch). As the cry comes, the 128 records' + 0xD bytes (block 0 + 0x20C4, 14 bytes
each) are read. Checked, each from a fresh load:
- into zones 426, 120 and 202: no patch is active after the warp alone, 30 frames on; after one step down, exactly
  the zone's patches (by the ROM's events) are active, the rest stay 0. The explainer reads the scan as running on
  the first field frame the player's tile differs from the location record's, for each patch person in a box around
  the player (`guess`: the loaded map's or the camera's);
- the records' other bytes do not change.
The explainer named the routine. About 1 min. usage: run.sh berry_active.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import check_events as ce  # noqa: E402
import script_commands as sc  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PATCHES_AT, PATCHES, RECORD, ACTIVE = 0x0227E1B0 + 0x20C4, 128, 14, 0xD
PATCH_LOOK, WARP, CRY = 100, 190, 76
ZONES = (426, 120, 202)
STEP_FRAMES, STEP_WAIT = 8, 30


def patches_of(rom: Rom) -> dict:
    """Each zone's patch people: their parameters and tiles."""
    ids = {p: i for i, p in rom.names.items()}
    events = Narc(rom.file(ids[ce.EVENTS]))
    h = rom.header
    arm9 = rom.data[h.arm9[0]:h.arm9[0] + h.arm9[3]]
    base = ce.ZONE_TABLE - h.arm9[2]
    out = {}
    for z in ZONES:
        f = ce.read_events(events.member(struct.unpack_from("<H", arm9, base + ce.ZONE_SIZE * z + 0x10)[0]))
        out[z] = [(struct.unpack_from("<H", r, 14)[0], *struct.unpack_from("<HH", r, 24)) for r in f["people"]
                  if struct.unpack_from("<H", r, 2)[0] == PATCH_LOOK]
    return out


def warped(nds: Nds, zone: int, x: int, z: int) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, done = [], []
    before = nds.read(PATCHES_AT, PATCHES * RECORD)

    def on73(addr, size):
        if not done:
            done.append(1)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, words(WARP, zone, 0, x, z, 0) + words(CRY, 25, 0, 2))

    def cried(addr, size):
        if not got:
            got.append(nds.read(PATCHES_AT, PATCHES * RECORD))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: cried}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(400):
        if f == 4:
            nds.hold()
        nds.run(1)
        if got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    if not got:
        return before, None, None
    nds.run(STEP_WAIT)
    still = nds.read(PATCHES_AT, PATCHES * RECORD)
    nds.hold("down")
    nds.run(STEP_FRAMES)
    nds.hold()
    nds.run(STEP_WAIT)
    return before, still, nds.read(PATCHES_AT, PATCHES * RECORD)


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    zones = patches_of(rom)
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    for zone, people in zones.items():
        n, x, z = people[0]
        before, still, after = warped(nds, zone, x, z + 1)
        if after is None:
            check(f"zone {zone}: the cry came", False, None)
            continue
        idle = {i for i in range(PATCHES) if still[RECORD * i + ACTIVE]}
        check(f"zone {zone}: none active after the warp alone", not idle, sorted(idle))
        active = {i for i in range(PATCHES) if after[RECORD * i + ACTIVE]}
        want = {p for p, _, _ in people}
        check(f"zone {zone}: after a step, patches {sorted(want)} active, no others", active == want, sorted(active))
        others = [i for i in range(PATCHES) if before[RECORD * i:RECORD * i + ACTIVE] != after[RECORD * i:RECORD * i + ACTIVE]]
        check(f"zone {zone}: no other byte changed", not others, others[:5])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
