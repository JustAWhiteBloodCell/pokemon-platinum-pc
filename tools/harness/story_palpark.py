"""Pal Park's lobby (zone 393) and its commands 597 and 598 (story-order.md, Pal Park), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to set 0x40C6 (the first
visit done) to 1, 0x40E0 (the best score) to 2000 and 0x40F3 (the return from the catching game) to 0, 1 or 2, then
`190 393 0 7 18 1`, the lobby's tile inside its door. Each run presses A every 30 frames from the 120th, counts the
handlers of 597 and 598 over 3000 frames and reads 0x40F3 at the end:
- 0x40F3 = 1: the lobby's level script runs its script 3, which clears 0x40F3 and runs 598 and 597;
- 0x40F3 = 0 or 2: neither runs, and 0x40F3 ends as it was (2's script 12 clears it).
About 1 min. usage: run.sh story_palpark.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
from ndsfs import Narc, Rom  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

LOBBY, DOOR_X, DOOR_Z = 393, 7, 18
FIRST_VISIT, BEST, RETURNED = 0x40C6, 0x40E0, 0x40F3
FRAMES = 3000
# The zone table in RAM (encounters.h, kZoneTable, ARM9 at 0x02000000): 24 bytes a zone, the script file at +4.
ZONES, ZONE_SIZE, SCRIPT_AT = 0x020E601C, 24, 4
PARK = 251  # the catching game's zone, which the desk warps to only after 596 = 1
SET_VARIABLE = 40
PRESS_FROM, PRESS_EVERY = 120, 30  # A through the lobby's messages


def enter(nds: Nds, returned: int) -> tuple[dict, int]:
    """Warps into the lobby with 0x40F3 = `returned`; the calls of 597 and 598, and 0x40F3 at the end."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    calls = {597: 0, 598: 0}

    def on73(addr, size):
        patch = (words(40, FIRST_VISIT, 1) + words(40, BEST, 2000) + words(40, RETURNED, returned)
                 + words(190, LOBBY, 0, DOOR_X, DOOR_Z, 1) + words(2))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

    def counter(command):
        def count(addr, size):
            calls[command] += 1
        return count

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 597): counter(597), sc.handler(nds, 598): counter(598)}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        if f == 4 or (f >= PRESS_FROM and f % PRESS_EVERY == 4):
            nds.hold()
        elif f >= PRESS_FROM and f % PRESS_EVERY == 0:
            nds.hold("a")
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return calls, nds.u16(sc.variable(RETURNED))


def setters(rom_path: str) -> dict:
    """The script files with `40 0x40F3 value`, each with the values it writes."""
    rom = Rom(Path(rom_path).read_bytes())
    ids = {path: i for i, path in rom.names.items()}
    narc = Narc(rom.file(ids["fielddata/script/scr_seq.narc"]))
    out = {}
    for i in range(narc.count):
        b, at = narc.member(i), 0
        while (at := b.find(struct.pack("<HH", SET_VARIABLE, RETURNED), at)) >= 0:
            out.setdefault(i, set()).add(struct.unpack_from("<H", b, at + 4)[0])
            at += 1
    return out


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    nds.load(str(sc.HOUSE))
    park = nds.u16(ZONES + ZONE_SIZE * PARK + SCRIPT_AT)
    found = setters(sys.argv[1])
    ones = sorted(f for f, values in found.items() if 1 in values)
    ok = ones == [park]
    failed += not ok
    print(f"{'ok  ' if ok else 'FAIL'} only zone {PARK}'s script file ({park}) sets 0x40F3 = 1: {found}", flush=True)
    for returned, runs in ((1, True), (0, False), (2, False)):
        calls, after = enter(nds, returned)
        ran = calls[597] > 0 and calls[598] > 0
        idle = calls[597] == 0 and calls[598] == 0
        ok = (ran and after == 0) if runs else (idle and after == (0 if returned == 2 else returned))
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 0x40F3 = {returned}: 597 x{calls[597]}, 598 x{calls[598]}, "
              f"0x40F3 after {after}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
