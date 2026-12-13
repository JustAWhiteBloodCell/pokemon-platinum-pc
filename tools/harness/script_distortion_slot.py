"""Command 799 (script-commands/700-799.md, Command 799), from the house state of script_commands.py: as the test-bed
script's 73 starts, the script after 73 is rewritten to a warp (190) into the Distortion World (zone 582 at (15, 25),
as the story's warp, file 388), 799, a cry and 2. As 799's handler (in overlay 9) starts, save section 10's special
slot (+ 0x700, 0x24 bytes) is planted: a kind, then bytes 1-35 each its own index + 0x40. Read as the cry comes.
Checked:
- with kind 9 and with kind 0: 799 zeroes the u16s at + 0x708, + 0x70A and + 0x70C, and changes no other byte of
  the slot;
- the script goes on in 799's frame.
About 1 min. usage: run.sh script_distortion_slot.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE_POINTER, TABLE, ENTRY, DATA = 0x021C0794, 0x2002C, 16, 0x14
SECTION, SLOT, SLOT_SIZE = 10, 0x700, 0x24
ZEROED = range(8, 14)  # + 0x708, + 0x70A and + 0x70C
DISTORTION_WORLD, ARRIVAL_X, ARRIVAL_Z = 582, 15, 25
FRAMES = 600


def ran(nds: Nds, kind: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    save = nds.u32(SAVE_POINTER)
    slot = save + DATA + nds.u32(save + TABLE + ENTRY * SECTION) + SLOT
    planted = bytes([kind]) + bytes(i + 0x40 for i in range(1, SLOT_SIZE))
    frame, got = [0], {}

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2,
                  words(190, DISTORTION_WORLD, 0, ARRIVAL_X, ARRIVAL_Z, 0) + words(799) + words(76, 25, 0) + words(2))

    def on799(addr, size):
        if "ran" not in got:
            got["ran"] = frame[0]
            nds.write(slot, planted)

    def cry(addr, size):
        if "cry" not in got:
            got["cry"] = frame[0]
            got["slot"] = nds.read(slot, SLOT_SIZE)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, 799): on799, sc.CRY: cry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(FRAMES):
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    got["planted"] = planted
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for kind in (9, 0):
        g = ran(nds, kind)
        if "ran" not in g or "cry" not in g:
            failed += 1
            print(f"FAIL kind {kind}: 799 ran {g.get('ran')}, cry {g.get('cry')}", flush=True)
            continue
        want = bytes(0 if i in ZEROED else b for i, b in enumerate(g["planted"]))
        changed = [hex(SLOT + i) for i in range(SLOT_SIZE) if g["slot"][i] != g["planted"][i]]
        ok = g["slot"] == want and g["cry"] == g["ran"]
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} kind {kind}: 799 at frame {g['ran']}, cry at {g['cry']}, changed {changed}",
              flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
