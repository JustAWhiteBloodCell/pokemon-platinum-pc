"""Command 797, the Griseous Orb back to the bag (script-commands/700-799.md, Command 797), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to gifts (150) of Giratina
(487) and Turtwig (387), each holding item H, `808 0` (Giratina's form by its item), `40 V 0x1234`, `797 V` (V a saved variable, 0x4080)
and a cry. At the cry each member's species, held item and form (as script_form.py decodes them), the variable and the
bag's Items pocket (block 0 + 0x630, saves.md) are read. Checked, each from a fresh load:
- H = 112, an empty pocket: the variable 0, both held items 0, the pocket holds item 112 x2, Giratina's form 0;
- H = 0: the variable 0, the pocket empty, the forms 0;
- H = 112, the pocket's first slot made item 112 x999 before the gifts: the variable 0xFF, both members keep item
  112, Giratina keeps form 1, the pocket is unchanged;
- the next command runs 1 frame after 797 when the orbs move, and in 797's frame when nothing moves (with no item, or
  the pocket full).
The explainer named the routines. About 40 s. usage: run.sh script_orb_back.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_form as sf  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ITEMS_POCKET = 0x0227E1B0 + 0x630
GIRATINA, TURTWIG, ORB, FULL = 487, 387, 112, 999
GIVE, FORM, SET_NUMBER, ORB_BACK, CRY = 150, 808, 40, 797, 76
RESULT, REFUSED = sc.LEFT_SIGN, 0xFF


def ran(nds: Nds, item: int, full: bool) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(addr, size):
        if full:
            nds.write(ITEMS_POCKET, struct.pack("<HH", ORB, FULL))
        run = (words(GIVE, GIRATINA, 5, item, 0x800C) + words(GIVE, TURTWIG, 5, item, 0x800C) + words(FORM, 0)
               + words(SET_NUMBER, RESULT, 0x1234) + words(ORB_BACK, RESULT) + words(CRY, 1, 0, 2))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, run)

    def oncry(addr, size):
        if "cry" not in got:
            got["cry"] = frame[0] - got.get("797", -99)
            got["party"] = [sf.member(nds, n) for n in range(2)]
            got["pocket"] = list(struct.unpack("<4H", nds.read(ITEMS_POCKET, 8)))
            got["result"] = nds.u16(sc.BLOCK + 2 * (RESULT - 0x4000))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry,
             sc.handler(nds, ORB_BACK): lambda a, n: got.setdefault("797", frame[0])}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(20):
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
    for item, full, result, party, pocket, after in (
            (ORB, False, 0, [(GIRATINA, 0, 0), (TURTWIG, 0, 0)], [ORB, 2, 0, 0], 1),
            (0, False, 0, [(GIRATINA, 0, 0), (TURTWIG, 0, 0)], [0, 0, 0, 0], 0),
            (ORB, True, REFUSED, [(GIRATINA, ORB, 1), (TURTWIG, ORB, 0)], [ORB, FULL, 0, 0], 0)):
        got = ran(nds, item, full)
        ok = got.get("party") == party and got.get("pocket") == pocket and got.get("result") == result and got.get("cry") == after
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 797 with item {item}{', the pocket full' if full else ''}: party {party},"
              f" pocket {pocket}, variable {result:#x}, the next command {after} frames on"
              + ("" if ok else f": {got}"), flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
