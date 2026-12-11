"""Commands 776 and 777 and special object 0xF1 (script-commands/700-799.md, Commands 776 and 777), from the house state of
script_commands.py: as the test-bed script's 73 starts, the test-bed script after 73 is rewritten to the case's
commands, then a cry (76 25 0) and 2. The people's records (16 of 0x128 bytes from the player's) are read at the
cry and 60 frames on; the error routine is watched. Checked, each from a fresh load:
- `776 4 9`: record 2, the first free one, is taken (bit 0 of its status word set, with 0x200 and 0x40000), with
  look 0x2000 and tile (4, 9) at +0x58/+0x60 and +0x64/+0x6C; the cry comes in 776's frame; the test-bed person's
  record does not change;
- `40 0x8004 4`, `776 0x8004 9`: the same tile, so each operand is a value;
- `776 4 9`, `94 0xF1` with one walk left, 95: no error; the record's tile becomes (3, 9) and the cry comes 21 frames
  after the 73, as for a walk of the test-bed person; her record does not move;
- `776 4 9`, `777`: record 2 is free again at the cry, in 777's frame.
About 1 min. usage: run.sh script_standin.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ERROR = 0x02022974
RECORD = 0x128
SLOT = sc.PLAYER_RECORD + 2 * RECORD


def record(nds: Nds) -> dict:
    w = lambda o: nds.u32(SLOT + o)  # noqa: E731
    return {"status": w(0), "look": w(0x10), "tile": (w(0x58), w(0x60)), "drawn": (w(0x64), w(0x6C))}


def ran(nds: Nds, patch: bytes) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {}

    def on73(addr, size):
        got["73"], got["her"] = frame[0], nds.read(sc.HER_RECORD, RECORD)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch(10) + words(76, 25, 0, 2) + struct.pack("<HHHH", 14, 1, 0xFE, 0))

    def cry(addr, size):
        if "cry" not in got:
            got["cry"], got["at cry"] = frame[0], record(nds)

    hooks = {sc.handler(nds, 73): on73, sc.CRY: cry, ERROR: lambda a, n: got.setdefault("error", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(90):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    got["end"], got["her same"] = record(nds), nds.read(sc.HER_RECORD, RECORD) == got.pop("her", None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    def made(r, tile):
        return r["status"] & 0x40201 == 0x40201 and r["look"] == 0x2000 and r["tile"] == tile and r["drawn"] == tile

    g = ran(nds, lambda _: words(776, 4, 9))
    check("776 4 9", made(g["at cry"], (4, 9)) and g["cry"] == g["73"] and g["her same"] and "error" not in g, g)
    g = ran(nds, lambda _: words(40, 0x8004, 4, 776, 0x8004, 9))
    check("776 0x8004 9 with 0x8004 at 4", made(g["at cry"], (4, 9)), g)
    # The list follows 95, the cry and 2: 10 bytes after the 94's offset field.
    g = ran(nds, lambda n: words(776, 4, 9) + struct.pack("<HHi", 94, 0xF1, n) + words(95))
    check("776, 94 0xF1 walk left, 95", made(g["end"], (3, 9)) and g["cry"] == g["73"] + 21 and g["her same"]
          and "error" not in g, g)
    g = ran(nds, lambda _: words(776, 4, 9, 777))
    check("776, 777", g["at cry"]["status"] & 1 == 0 and g["cry"] == g["73"] and "error" not in g, g)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
