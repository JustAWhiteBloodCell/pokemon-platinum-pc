"""Command 477 cases 55 and 16 (script-commands/400-499.md, Command 477), from the house state of script_commands.py,
the test-bed script replaced as 73 starts. Predicted (the explainer's reading, tower-cases-2.txt and
tower-work-cases.txt):
- 55 2 gives W + 0x10's bits 5-7 (the partner 477 50 set); 55 1 in mode 2 the ARM9's u16 at 0x020EBC78 + 2 × that
  partner, in another mode 0x61 when W + 0x12 is not 0, else 0; 55 0 gives 0x61 when the player's gender (W + 0x11)
  is not 0, else 0;
- 16 with no Wi-Fi data in the save gives 1 and opens nothing.
About 1 min. usage: run.sh script_tower_looks.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_tower_work as tw  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

LOOKS = 0xEBC78  # ARM9 file offset
OUT = [0x4050, 0x4052, 0x4054]


def ran(nds: Nds, patch: bytes) -> dict:
    got = {}

    def on73(addr, size):
        if "fs" in got:
            return
        got["fs"] = nds.u32(nds.register("r0") + tw.FIELD_SYSTEM)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(2))

    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    at = sc.handler(nds, 73)
    nds.hook("exec", at, on73)
    for v in OUT:
        nds.write(sc.variable(v), b"\x77\x00")
    nds.hold("a")
    for f in range(80):
        if f == 4:
            nds.hold()
        nds.run(1)
    nds.hook("exec", at, None)
    w = nds.u32(got["fs"] + tw.WORK)
    return {"r": [nds.u16(sc.variable(v)) for v in OUT], "gender": nds.u8(w + 0x11) if w else None,
            "link": nds.u8(w + 0x12) if w else None}


def main() -> int:
    rom = Path(sys.argv[1]).read_bytes()
    off = struct.unpack_from("<I", rom, 0x20)[0]
    looks = struct.unpack_from("<8H", rom, off + LOOKS)
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}" + ("" if ok else f" (predicted {want})"), flush=True)

    t = tw.TOWER
    for partner in (0, 3, 4):
        got = ran(nds, words(tw.MAKE, 0, 2, t, 50, partner, 0, t, 55, 2, OUT[0], t, 55, 1, OUT[1], t, 55, 0, OUT[2]))
        check(f"mode 2, partner {partner}: 55 2, 1, 0", got["r"],
              [partner, looks[partner], 0x61 if got["gender"] else 0])
    got = ran(nds, words(tw.MAKE, 0, 0, t, 55, 1, OUT[0], t, 16, 0, OUT[1]))
    check("mode 0: W + 0x12", got["link"], 0)
    check("mode 0: 55 1, 16", got["r"][:2], [0, 1])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
