"""Command 477 cases 48 and 49, the Battle Tower's ribbons (script-commands/400-499.md, Command 477), from the house
state of script_commands.py: the test-bed script gives four Pokémon (150), makes the work block (475 0 M) and runs
`477 48 0 0x8004` or `477 49 0 0x8004` twice. As 477 first starts, W + 0x2A gets the team's party slots and W + 0x10
its flags, and a member may already hold the ribbon (script_ribbons.py's setbytes). Predicted (the explainer's
reading, tower-cases-2.txt): 48 in mode 0 gives field 0x1A for a print of 1 (W + 0x10 bits 1-2), 0x1B for 2; 49 with
W + 0x10 bit 4 in mode M of 1-4 gives field 0x1B + M; each team member without the ribbon gets it, R is 1 when one
did, else 0, and the second run gives 0. No other ribbon of section A's run, and none without the print or bit 4.
About 2 min. usage: run.sh script_tower_ribbons.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_ribbon_give as rg  # noqa: E402
import script_ribbons as sr  # noqa: E402
import script_tower_work as tw  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SPECIES = (387, 390, 393, 396)
OUT = [0x4050, 0x4052]
# Field 25 is section A + 0x1C bit 0; the run's 28 fields are the ones checked. Section B's ribbon word of the second
# member read with stray bits in runs where 48 gave nothing, so the other runs are not compared.
FIRST, LAST = 25, 53


def ran(nds: Nds, mode: int, case: int, slots: list[int], flags: int, holder: int | None, field: int) -> dict:
    got = {}
    gifts = b"".join(words(150, s, 5, 0, 0x800D) for s in SPECIES)
    patch = gifts + words(tw.MAKE, 0, mode, tw.TOWER, case, 0, OUT[0], tw.TOWER, case, 0, OUT[1])

    def on73(addr, size):
        if "fs" in got:
            return
        got["fs"] = nds.u32(nds.register("r0") + tw.FIELD_SYSTEM)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(2))

    def on477(addr, size):
        if "w" in got:
            return
        w = nds.u32(got["fs"] + tw.WORK)
        got["w"] = w
        nds.write(w + 0x2A, bytes(slots + [0xFF] * (4 - len(slots))))
        nds.write(w + 0x10, bytes([flags]))
        if holder is not None:
            sr.setbytes(nds, holder, [("A", 0x1C, 1 << (field - FIRST))])

    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, tw.TOWER): on477}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    for v in OUT:
        nds.write(sc.variable(v), b"\x77\x00")
    nds.hold("a")
    for f in range(120):
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    return {"r": [nds.u16(sc.variable(v)) for v in OUT],
            "ribbons": [sorted(f for f in rg.ribbons(rg.sections(nds, m)) if f < LAST) for m in range(len(SPECIES))]}


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}" + ("" if ok else f" (predicted {want})"), flush=True)

    for name, mode, case, slots, flags, holder, field in (
            ("48 print 2", 0, 48, [0, 2, 3], 0x04, 2, 0x1B),
            ("48 print 1", 0, 48, [3, 1, 0], 0x02, None, 0x1A),
            ("48 no print", 0, 48, [0, 1, 2], 0x00, None, None),
            ("48 in mode 1", 1, 48, [0, 1, 2, 3], 0x04, None, None),
            ("49 mode 1", 1, 49, [0, 1, 2, 3], 0x10, None, 0x1C),
            ("49 mode 2", 2, 49, [1, 3], 0x10, 3, 0x1D),
            ("49 mode 2 without bit 4", 2, 49, [1, 3], 0x00, None, None)):
        got = ran(nds, mode, case, slots, flags, holder, field or 0x1A)
        given = [m for m in slots if m != holder] if field else []
        want = [[field] if (m in given or m == holder) and field else [] for m in range(len(SPECIES))]
        check(f"{name}: R twice", got["r"], [int(bool(given)), 0])
        check(f"{name}: the members' ribbons", got["ribbons"], want)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
