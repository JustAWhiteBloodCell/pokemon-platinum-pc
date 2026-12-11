"""The zone's weather word, and commands 195 (Flash) and 196 (Defog) that clear it (script-commands/100-199.md, Commands 195 and
196), from the house state of script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is
rewritten to a warp (190) to a zone's first warp tile, then 2, or then 195 or 196 and 2. The word is the u16 at RAM
0x0227F496, block 0 + 0x53A, the zone word's record + 0x66; the explainer named the routines. Checked, 250 frames after
the warp:
- with 2 after the warp, the word is the zone header's byte 0x14 for zones 259 (1), 382 (2), 210 (6), 172 (8),
  262 (9), 220 (13), 219 (14), 203 (23), 308 (26), 270 (27), 263 (28) and 212 (29), and 0 in the house (412, 0);
- 195 or 196 after the warp to zone 219 or 212 leave it 0.
About 1 min. usage: run.sh script_weather.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "re"))
import check_events as ce  # noqa: E402
import script_commands as sc  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

WEATHER = 0x0227F496
ZONES = 0x020E601C
HEADER = 24


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    ids = {p: i for i, p in rom.names.items()}
    h = rom.header
    arm9 = rom.data[h.arm9[0]:h.arm9[0] + h.arm9[3]]
    base = ZONES - h.arm9[2]
    events = Narc(rom.file(ids[ce.EVENTS]))
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")

    def weather_after(zone: int, command: int | None) -> int:
        ev = struct.unpack_from("<H", arm9, base + HEADER * zone + 0x10)[0]
        x, z = struct.unpack_from("<HH", ce.read_events(events.member(ev))["warps"][0], 0)
        nds.load(str(sc.HOUSE))
        sc.keys(nds, sc.TO_HER)
        rewritten = []

        def on73(addr, size):
            if rewritten:
                return
            rewritten.append(1)
            patch = words(190, zone, 0, x, z, 1) + (words(command) if command else b"") + words(2)
            nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)

        nds.hook("exec", sc.handler(nds, 73), on73)
        nds.hold("a")
        nds.run(4)
        nds.hold()
        nds.run(250)
        nds.hook("exec", sc.handler(nds, 73), None)
        return nds.u16(WEATHER)

    results = []

    def check(name, got, want):
        results.append(got == want)
        print(f"{'ok  ' if got == want else 'FAIL'} {name}: {got}", flush=True)

    for zone in (412, 259, 382, 210, 172, 262, 220, 219, 203, 308, 270, 263, 212):
        check(f"zone {zone}", weather_after(zone, None), arm9[base + HEADER * zone + 0x14])
    for zone in (219, 212):
        for command in (195, 196):
            check(f"zone {zone} then {command}", weather_after(zone, command), 0)
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
