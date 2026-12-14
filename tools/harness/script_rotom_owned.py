"""Command 770, which Rotom forms the player owns (script-commands/700-799.md, Command 770), from the house state of
script_commands.py, run as script_day_care.py: as the test-bed script's 73 starts, the script after it is rewritten to
a gift (150) of Rotom (479), 772 to set its form, then the case's commands, `770 0x4080 0x4081 0x4082 0x4083 0x4084`
(the variables set to 7 first), a cry and 2. The variables are read after the cry. Checked, each from a fresh load:
- party: the Rotom of form 2 gives 0, 1, 0, 0, 0;
- Day Care: form 3, then left there (432 on its slot): 0, 0, 1, 0, 0, and the party one smaller;
- box: form 4; as a second 772 (back to form 0) starts, the party entry's first 0x88 bytes are copied to box 18's slot
  30 (block 1, RAM 0x0228B0DC, + 4 + 17 x 0xFF0 + 29 x 0x88): 0, 0, 0, 1, 0;
- form 0 only: all 0.
About 30 s. usage: run.sh script_rotom_owned.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_teach_move as tm  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ROTOM, GIVE, CHANGE, LEAVE, OWNED, CRY, END = 479, 150, 772, 432, 770, 76, 2
R = 0x4080
BLOCK1 = 0x0228B0DC
LAST_BOX_SLOT = BLOCK1 + 4 + 17 * 0xFF0 + 29 * 0x88
BOX_ENTRY = 0x88
SLOT = b"\xee\xee"


def change(form: int) -> bytes:
    return words(CHANGE) + SLOT + words(0, 0, form)


def ran(nds: Nds, middle: bytes, box=False) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {"changes": 0}
    script = (words(GIVE, ROTOM, 5, 0, 0x800C) + middle + words(OWNED, R, R + 1, R + 2, R + 3, R + 4)
              + words(CRY, 0x800C, 0, END))

    def on73(addr, size):
        if "count" in got:
            return
        got["count"] = nds.u32(tm.BLOCK0 + tm.PARTY_COUNT)
        for i in range(5):
            nds.w16(sc.variable(R + i), 7)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script.replace(SLOT, struct.pack("<H", got["count"])))

    def on772(addr, size):
        got["changes"] += 1
        if box and got["changes"] == 2:
            at = tm.BLOCK0 + tm.PARTY + tm.ENTRY * got["count"]
            nds.write(LAST_BOX_SLOT, nds.read(at, BOX_ENTRY))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, CHANGE): on772, sc.CRY: lambda a, n: got.setdefault("cry", True)}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for frame in range(900):
        if frame == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    got["vars"] = [nds.u16(sc.variable(R + i)) for i in range(5)]
    got["party"] = nds.u32(tm.BLOCK0 + tm.PARTY_COUNT)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    party = ran(nds, change(2))
    check("party form 2", party["vars"] == [0, 1, 0, 0, 0], party["vars"])
    care = ran(nds, change(3) + words(LEAVE) + SLOT)
    check("Day Care form 3", care["vars"] == [0, 0, 1, 0, 0] and care["party"] == care["count"],
          {"vars": care["vars"], "party": care["party"], "before": care.get("count")})
    box = ran(nds, change(4) + change(0), box=True)
    check("box form 4", box["vars"] == [0, 0, 0, 1, 0] and box["changes"] == 2, box["vars"])
    plain = ran(nds, b"")
    check("form 0 only", plain["vars"] == [0, 0, 0, 0, 0], plain["vars"])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
