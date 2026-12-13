"""Command 815, whether the party holds an item (script-commands/800-899.md, Command 815), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to gifts (150) of Turtwig and
Chimchar at level 5, `815 135 0x8001`, `815 136 0x8002` and cries of 0x8001 and 0x8002. As 815 first starts, members'
held items (section A + 2) and egg bits (B + 0x13 bit 6) are set as script_id_lottery.py sets bytes. Checked, each
from a fresh load:
- no held items: 0 and 0;
- Chimchar holds 135: 1 and 0; Turtwig holds 136: 0 and 1;
- an egg holding 135 counts: 1 and 0.
About 1 min. usage: run.sh script_held_item.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
import script_id_lottery as lot  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

HOLDS, CRY = 815, 76
TURTWIG, CHIMCHAR, ADAMANT_ORB, LUSTROUS_ORB = 387, 390, 135, 136
HELD_AT, EGG_AT, EGG_BIT = 2, 0x13, 0x40


def answers(nds: Nds, members: list) -> list:
    """members: for each of the two, a dict of held (an item id) and egg."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {"cries": []}
    script = (words(150, TURTWIG, 5, 0, 0x800C, 150, CHIMCHAR, 5, 0, 0x800C, HOLDS, ADAMANT_ORB, 0x8001,
                    HOLDS, LUSTROUS_ORB, 0x8002) + words(CRY, 0x8001, 0, CRY, 0x8002, 0, 2))

    def on73(a, n):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    def onholds(a, n):
        if got.get("set"):
            return
        got["set"] = True
        for s, m in enumerate(members):
            item = m.get("held", 0)
            sets = [("A", HELD_AT, item & 0xFF), ("A", HELD_AT + 1, item >> 8)]
            if m.get("egg"):
                sets += [("B", EGG_AT, EGG_BIT)]
            lot.setbytes(nds, bt.PARTY + bt.ENTRY * s, sets)

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, HOLDS): onholds,
             sc.CRY: lambda a, n: got["cries"].append(nds.register("r0"))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(900):
        if f == 4:
            nds.hold()
        nds.run(1)
        if len(got["cries"]) >= 2:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got["cries"]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for name, members, want in [("none held", [{}, {}], [0, 0]),
                                ("Chimchar holds 135", [{}, {"held": ADAMANT_ORB}], [1, 0]),
                                ("Turtwig holds 136", [{"held": LUSTROUS_ORB}, {}], [0, 1]),
                                ("an egg holds 135", [{"held": ADAMANT_ORB, "egg": True}, {}], [1, 0])]:
        got = answers(nds, members)
        check(name, got == want, got)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
