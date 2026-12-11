"""Command 808, Giratina's form (script-commands/800-899.md, Command 808), from the house state of
script_commands.py: as the
test-bed script's 73 starts, the script after 73 is rewritten to gifts (150) of Giratina (487) and Turtwig (387),
both holding the same item, `808 V` once or twice, a cry and an end. At the cry each party member's species, held item
and form (section B + 0x18, bits 3-7) are decoded. The error routine (0x02022974) is hooked. Checked, each from a fresh
load:
- the gifts have form 0; `808 0` gives Giratina form 1 when it holds item 112 and 0 when it holds none, in either
  party slot; `808 1` and `808 2` give form 1 whatever it holds; `808 1` then `808 0` gives 0 with no item;
- V is a value: 0x8004, which holds 0 here, acts as 0;
- Turtwig keeps form 0; nothing calls the error routine;
- each 808 holds the script 1 frame: the cry comes 1 frame after one 808 and 2 after two.
The explainer named the routines and the field. About 30 s. usage: run.sh script_form.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ERROR = 0x02022974
GIRATINA, TURTWIG, ORB = 487, 387, 112
GIVE, FORM, CRY = 150, 808, 76
FORM_HALF = 12  # section B's halfword + 0x18, whose low byte holds the form in bits 3-7


def member(nds: Nds, slot: int) -> tuple:
    e = nds.read(bt.PARTY + bt.ENTRY * slot, bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", e)
    s = bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)
    order = bt.ORDERS[(pid >> 13 & 31) % 24]
    a, b = 16 * order.index("A"), 16 * order.index("B")
    return s[a], s[a + 1], (s[b + FORM_HALF] & 0xFF) >> 3


def ran(nds: Nds, item: int, values: list[int], first=GIRATINA) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]
    second = TURTWIG if first == GIRATINA else GIRATINA

    def on73(addr, size):
        gifts = words(GIVE, first, 5, item, 0x800C) + words(GIVE, second, 5, item, 0x800C)
        forms = b"".join(words(FORM, v) for v in values)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, gifts + forms + words(CRY, 1, 0, 2))

    def oncry(addr, size):
        if "cry" not in got:
            got["cry"] = frame[0] - got.get("808", frame[0])
            got["party"] = [member(nds, n) for n in range(2)]

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry, sc.handler(nds, FORM): lambda a, n: got.setdefault("808", frame[0]),
             ERROR: lambda a, n: got.setdefault("error", frame[0])}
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
    for item, values, first, forms in ((ORB, [], GIRATINA, (0, 0)), (ORB, [0], GIRATINA, (1, 0)),
                                       (0, [0], GIRATINA, (0, 0)), (0, [1], GIRATINA, (1, 0)),
                                       (0, [1, 0], GIRATINA, (0, 0)), (ORB, [2], GIRATINA, (1, 0)),
                                       (ORB, [0], TURTWIG, (0, 1)), (0, [0x8004], GIRATINA, (0, 0))):
        got = ran(nds, item, values, first)
        species = (first, TURTWIG if first == GIRATINA else GIRATINA)
        want = [(s, item, f) for s, f in zip(species, forms)]
        ok = got.get("party") == want and got.get("cry") == len(values) and "error" not in got
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} item {item}, 808 {values}: {got}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
