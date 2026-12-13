"""798 (script-commands/700-799.md, Command 798), from the house state of script_commands.py: the test-bed script's 73
is rewritten to give a level-50 Giratina holding the Griseous Orb (item 112), take form 1 by 808 0, then run 798 on its
slot into R, 766 112 into R + 1, and 798 0xFF into R + 2 (written 7 before). Checked: R is 0, the bag holds one Orb
more than before (766), the member holds no item and is in form 0 (section A + 2, B + 0x18 bits 3-7), and R + 2 is
0 (the variable is set before slot 0xFF returns). About 20 s. usage: run.sh day_care_orb.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import day_care_egg as de  # noqa: E402
import script_commands as sc  # noqa: E402
import script_day_care as dc  # noqa: E402
import script_teach_move as tm  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

GIRATINA, ORB, LEVEL = 487, 112, 50
RETURN_ORB, ITEM_COUNT, GIRATINA_FORMS, SET_VARIABLE = 798, 766, 808, 40
FORM_AT, FORM_SHIFT = 0x18, 3


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    before = {}

    def counted(n: Nds, got: dict):
        e = de.sections(n.read(tm.BLOCK0 + tm.PARTY + tm.ENTRY * got["count"], 0x88))
        before["form"] = e["B"][FORM_AT] >> FORM_SHIFT
        before["item"] = struct.unpack_from("<H", e["A"], 2)[0]
        return True

    script = (words(dc.GIVE, GIRATINA, LEVEL, ORB, dc.R) + words(ITEM_COUNT, ORB, dc.R + 3)
              + words(GIRATINA_FORMS, 0) + words(SET_VARIABLE, dc.R + 2, 7)
              + words(RETURN_ORB, 0xEEEE, dc.R) + words(ITEM_COUNT, ORB, dc.R + 1)
              + words(RETURN_ORB, 0xFF, dc.R + 2) + words(dc.CRY, GIRATINA, 0) + words(dc.END))
    g = dc.ran(nds, script, {SET_VARIABLE: counted})
    v = g["vars"]
    e = de.sections(nds.read(tm.BLOCK0 + tm.PARTY + tm.ENTRY * g["count"], 0x88))
    after = {"form": e["B"][FORM_AT] >> FORM_SHIFT, "item": struct.unpack_from("<H", e["A"], 2)[0]}
    got = {"vars": v[:4], "before": before, "after": after}
    check("before 798: Giratina in form 1 holding the Orb", before == {"form": 1, "item": ORB}, got)
    check("798: R 0, one Orb more in the bag, no item held, form 0", v[0] == 0 and v[1] == v[3] + 1
          and after == {"form": 0, "item": 0}, got)
    check("798 0xFF: the variable is 0", v[2] == 0, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
