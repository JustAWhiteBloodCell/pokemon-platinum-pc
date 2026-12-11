"""Command 574, Mystery Gift delivery (script-commands/500-599.md, Command 574), from the house state of script_commands.py: as
the test-bed script's 73 starts, a gift is planted in save block 0x1F's first slot (or none), the script after 73 is
rewritten to a run of 574 modes writing 0x4080-0x4085 and a cry, and the routines are hooked (the bag's room check
0x0207D55C and add 0x0207D570). Block 0x1F lies at the save (the word at 0x021C0794) + 0x14 + the word at save +
0x2002C + 16 x 0x1F; its 8 slots, 0x104 bytes each, start at + 0x100: a u16 type, u16 flags and 0x100 bytes of data.
Checked, each from a fresh load:
- no gift: `574 0`, `574 1 v`, `574 2 v`, `574 7` write 0 and 0, and nothing else is called;
- a bag item (type 3, item 17 at the data): mode 1 writes 1, mode 2 writes 3, mode 3 writes 1 with the bag's room
  check called for item 17; mode 5 writes bank 379 and entry 9, mode 6 bank 379 and entry 5 (the lines' bank and
  entry, by the explainer's reading); mode 4 calls the bag's add for item 17 and leaves the slot's type 0;
- the cry comes in 73's frame: every mode goes on at once.
The explainer named the routines and the layout. About 1 min. usage: run.sh script_mystery_gift.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

GIFT, CRY = 574, 76
SAVE_POINTER, BLOCK, SLOTS = 0x021C0794, 0x1F, 0x100
ROOM, ADD = 0x0207D55C, 0x0207D570
ITEM_GIFT, ITEM = 3, 17
LINES, RECEIVED_LINE, FAILED_LINE = 379, 9, 5
OUT = [sc.LEFT_SIGN + k for k in range(6)]


def ran(nds: Nds, planted: bool, run: bytes) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, done = {"calls": []}, [0], []

    def slot() -> int:
        save = nds.u32(SAVE_POINTER)
        return save + 0x14 + nds.u32(save + 0x2002C + 16 * BLOCK) + SLOTS

    def on73(addr, size):
        if not done:
            done.append(1)
            got["at"] = frame[0]
            if planted:
                nds.write(slot(), struct.pack("<HH", ITEM_GIFT, 0) + struct.pack("<I", ITEM))
            for v in OUT:
                nds.write(sc.BLOCK + 2 * (v - 0x4000), struct.pack("<H", 0xBEEF))
            nds.write(nds.u32(nds.register("r0") + 8) + 2, run + words(CRY, 1, 0, 2))

    def on_cry(addr, size):
        if "cry" not in got:
            got["cry"] = frame[0]
            got["out"] = [nds.u16(sc.BLOCK + 2 * (v - 0x4000)) for v in OUT]
            got["type"] = nds.u16(slot())

    hooks = {sc.handler(nds, 73): on73, sc.CRY: on_cry,
             ROOM: lambda a, s: got["calls"].append(("room", nds.register("r1"))),
             ADD: lambda a, s: got["calls"].append(("add", nds.register("r1")))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(30):
        if "cry" in got:
            break
        frame[0] = f
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def report(ok: bool, what: str, got: dict) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {what}" + ("" if ok else f": {got}"), flush=True)

    o = OUT
    got = ran(nds, False, words(GIFT, 0, GIFT, 1, o[0], GIFT, 2, o[1], GIFT, 7))
    report(got.get("out", [None])[:2] == [0, 0] and not got["calls"] and got.get("cry") == got.get("at"),
           "no gift: modes 1 and 2 write 0, nothing called, in 73's frame", got)
    got = ran(nds, True, words(GIFT, 0, GIFT, 1, o[0], GIFT, 2, o[1], GIFT, 3, o[2], GIFT, 5, o[3], o[4], GIFT, 7))
    report(got.get("out", [None])[:5] == [1, ITEM_GIFT, 1, LINES, RECEIVED_LINE] and got["calls"] == [("room", ITEM)]
           and got.get("type") == ITEM_GIFT and got.get("cry") == got.get("at"),
           f"item gift: mode 1 writes 1, mode 2 {ITEM_GIFT}, mode 3 1 after the room check for {ITEM}, mode 5"
           f" {LINES} and {RECEIVED_LINE}", got)
    got = ran(nds, True, words(GIFT, 0, GIFT, 6, o[3], o[4], GIFT, 4, GIFT, 7))
    lines = got.get("out", [None] * len(OUT))[3:5]
    report(("add", ITEM) in got["calls"] and got.get("type") == 0 and lines == [LINES, FAILED_LINE]
           and got.get("cry") == got.get("at"),
           f"item gift: mode 6 writes {LINES} and {FAILED_LINE}; mode 4 adds {ITEM} to the bag and leaves the slot's"
           " type 0", got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
