"""A new game's berry patches (docs/design/berries.md, State), from the house state of script_commands.py, a new game
just past the intro: save section 10's 128 records of 14 bytes (block 0 + 0x20C4) against overlay 57's table at +
0x220, 118 pairs of u16 (a berry's item, a count), and nuts_data.narc's hours. Checked:
- patch n < 118 is pair n's berry ripe: berry item - 148, stage 5, the u16 hours x 60 x 4 (four stage lengths), 0
  leftover and regrows, the count ready, moisture 100, 3 yield points, no mulch, not active;
- the game fills patches 118-127 the same way, from what follows the table: overlay 57's file ends after two empty
  pairs, and past them lies memory outside the file, so those patches got whatever items it held (here mostly past
  the berries, berry bytes such as 0x6C and 0x71, and once berry 12) with stage 5, moisture 100 and 3 points. No person names those patches (tools/re:
  the patches' parameters are 0-117), and a save keeps them as they are.
About 20 s. usage: run.sh berry_garden.py ROM
"""
import pathlib
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import script_commands as sc  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

BLOCK0 = 0x0227E1B0
PATCHES_AT, PATCHES, PATCH_SIZE = 0x20C4, 128, 14
OVERLAY, TABLE_AT, STARTING = 57, 0x220, 118
HOURS_AT = 4


def main() -> int:
    rom = Rom(pathlib.Path(sys.argv[1]).read_bytes())
    ids = {p: i for i, p in rom.names.items()}
    overlay = rom.file(next(o for o in rom.overlays if o.id == OVERLAY).file_id)
    pairs = struct.unpack_from(f"<{2 * STARTING}H", overlay, TABLE_AT)
    nuts = Narc(rom.file(ids["itemtool/itemdata/nuts_data.narc"]))
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    wrong = []
    for n in range(STARTING):
        item, count = pairs[2 * n], pairs[2 * n + 1]
        hours = nuts.member(item - 149)[HOURS_AT]
        want = bytes([item - 148, 5]) + struct.pack("<HHHH", hours * 60 * 4, 0, 0, count) + bytes([100, 3, 0, 0])
        got = nds.read(BLOCK0 + PATCHES_AT + PATCH_SIZE * n, PATCH_SIZE)
        if got != want:
            wrong.append((n, got.hex(), want.hex()))
    check(f"patches 0-{STARTING - 1} are overlay 57's pairs, ripe", not wrong, wrong[:3])
    tail = overlay[TABLE_AT + 4 * STARTING:]
    check("overlay 57 ends after two empty pairs", tail == bytes(8), tail.hex())
    rest = [nds.read(BLOCK0 + PATCHES_AT + PATCH_SIZE * n, PATCH_SIZE) for n in range(STARTING, PATCHES)]
    check(f"patches {STARTING}-{PATCHES - 1}: stage 5, moisture 100, 3 points",
          all(r[1] == 5 and r[0xA] == 100 and r[0xB] == 3 for r in rest), [r.hex() for r in rest[:3]])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
