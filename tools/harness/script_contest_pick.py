"""Commands 404 and 405, the contest's entry pick (script-commands/400-499.md, Commands 404 and 405), from the house
state of script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to gifts (150) of
Turtwig and Chimchar at level 5 (two moves each), `40 0x8004 B`, `40 0x8005 C`, `404 0 0x8004 0x8005 D`,
`405 0x8001 0x8002` and cries of 0x8001 and 0x8002. As 404 starts, members' ribbon words (section C + 0x18, ribbon
fields 123-154), moves (section B + 0) and egg bits (B + 0x13 bit 6) are set as script_id_lottery.py sets bytes. The
party screen's check of each member as it opens (0x0207F094, which the explainer named) leaves bit 0x8000 of the
u16 at its work + 0x712 + 0x2C x slot set for a member that may enter; that work is the check's r0. Then B leaves the
screen, or A twice enters the member under the cursor. Checked, each from a fresh load:
- with B = 1 in category 0, only a member with ribbon field 123 may enter; with D non-zero, both may;
- the rank is the count of the category's four ribbons: B = 2 in category 2 takes fields 131 and 132;
- moves (Tackle, none, Withdraw, none) count as one, so the member may not enter; an egg may not enter;
- B gives 0x8001 = 0xFF and 0x8002 = 0; A on slot 0, then A on the first item, gives 0 and 0.
About 2 min. usage: run.sh script_contest_pick.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_id_lottery as lot  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PICK, RESULT, CHECK = 404, 405, 0x0207F094
TURTWIG, CHIMCHAR, TACKLE, WITHDRAW = 387, 390, 33, 110
ENTRY_FLAGS, ENTRY_STRIDE, MAY_ENTER = 0x712, 0x2C, 0x8000
RIBBONS_AT, EGG_AT, EGG_BIT = 0x18, 0x13, 0x40


def u32(value: int, at: int, section: str) -> list:
    return [(section, at + i, value >> 8 * i & 0xFF) for i in range(4)]


def picked(nds: Nds, b: int, c: int, d: int, members: list, keys: str = "b") -> dict:
    """members: for each of the two, a dict of ribbons (the u32), moves (four ids) and egg."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {"cries": [], "work": None}
    script = (words(150, TURTWIG, 5, 0, 0x800C, 150, CHIMCHAR, 5, 0, 0x800C, 40, 0x8004, b, 40, 0x8005, c,
                    PICK, 0, 0x8004, 0x8005, d, RESULT, 0x8001, 0x8002) + words(76, 0x8001, 0, 76, 0x8002, 0, 2))

    def on73(a, n):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    def onpick(a, n):
        got["404"] = frame[0]
        import battle_turns as bt
        for s, m in enumerate(members):
            sets = u32(m.get("ribbons", 0), RIBBONS_AT, "C")
            if "moves" in m:
                sets += [("B", 2 * i + k, mv >> 8 * k & 0xFF) for i, mv in enumerate(m["moves"]) for k in (0, 1)]
            if m.get("egg"):
                sets += [("B", EGG_AT, EGG_BIT)]
            lot.setbytes(nds, bt.PARTY + bt.ENTRY * s, sets)

    def oncheck(a, n):
        got["work"] = nds.register("r0")

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, PICK): onpick, CHECK: oncheck,
             sc.CRY: lambda a, n: got["cries"].append(nds.register("r0"))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(900):
        frame[0] = f
        if f == 4:
            nds.hold()
        at = f - got.get("404", 10 ** 6)
        if at == 150 and got["work"]:
            got["may"] = [nds.u16(got["work"] + ENTRY_FLAGS + ENTRY_STRIDE * i) & MAY_ENTER != 0 for i in range(2)]
        for i, key in enumerate(keys):
            if at == 150 + 40 * i:
                nds.hold(key)
            if at == 154 + 40 * i:
                nds.hold()
        nds.run(1)
        if len(got["cries"]) >= 2:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    one = {"ribbons": 1}
    cases = [("B 1, category 0: the member with field 123", (1, 0, 0, [one, {}]), [True, False]),
             ("D non-zero: both", (1, 0, 1, [one, {}]), [True, True]),
             ("B 2, category 2: fields 131 and 132", (2, 2, 0, [one, {"ribbons": 0x300}]), [False, True]),
             ("moves Tackle, none, Withdraw: one", (0, 0, 1, [{"moves": [TACKLE, 0, WITHDRAW, 0]}, {}]), [False, True]),
             ("an egg", (0, 0, 1, [{"egg": True}, {}]), [False, True])]
    for name, args, want in cases:
        g = picked(nds, *args)
        check(name, g.get("may") == want and g["cries"] == [0xFF, 0], (g.get("may"), g["cries"]))
    g = picked(nds, 0, 0, 1, [{}, {}], "aa")
    check("A on slot 0, A on the first item", g["cries"] == [0, 0], g["cries"])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
