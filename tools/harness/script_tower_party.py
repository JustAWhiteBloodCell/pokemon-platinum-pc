"""Command 477 case 1, whether the party can make a Battle Tower team (script-commands/400-499.md, Command 477), from
the house state of script_commands.py: the test-bed script gives the party by 150 (species, item) and 151 (an egg),
optionally makes the work block (475 0 0: a team of 3), then runs `477 1 N 0x4050`. Predicted (the explainer's
reading, cmds-477-527-567-727.txt and tower-work-cases.txt): N is V, or W + 0xE for V 0; the members that may enter
are those not eggs and not one of the 18 species of the ARM9's list at 0x020F05BE, a member that repeats an earlier
one's species and item dropped; R is 1 when N of them have different species and different held items (none not
counted), else 0; the search covers teams of 2, 3 and 4 only, so another N gives 0.
About 2 min. usage: run.sh script_tower_party.py ROM
"""
import sys
from itertools import combinations
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_tower_work as tw  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

OUT, EGG = 0x4050, "egg"
BANNED = {150, 151, 249, 250, 251, 382, 383, 384, 385, 386, 483, 484, 487, 489, 490, 491, 492, 493}


def predicted(party: list, n: int) -> int:
    if not 2 <= n <= 4:
        return 0
    able, seen = [], []
    for member in party:
        if member[0] == EGG or member[0] in BANNED or member in seen:
            continue
        seen.append(member)
        able.append(member)
    for group in combinations(able, n):
        species = [m[0] for m in group]
        items = [m[1] for m in group if m[1]]
        if len(set(species)) == n and len(set(items)) == len(items):
            return 1
    return 0


def ran(nds: Nds, party: list, n: int, block: bool) -> int:
    got = {}
    gifts = b"".join(words(151, m[1], 0) if m[0] == EGG else words(150, m[0], 5, m[1], 0x800D) for m in party)
    patch = gifts + (words(tw.MAKE, 0, 0) if block else b"") + words(tw.TOWER, 1, n, OUT)

    def on73(addr, size):
        if got:
            return
        got["at"] = True
        nds.write(nds.u32(nds.register("r0") + 8) + 2, patch + words(2))

    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    at = sc.handler(nds, 73)
    nds.hook("exec", at, on73)
    nds.write(sc.variable(OUT), b"\x77\x00")
    nds.hold("a")
    for f in range(80):
        if f == 4:
            nds.hold()
        nds.run(1)
    nds.hook("exec", at, None)
    return nds.u16(sc.variable(OUT))


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}" + ("" if ok else f" (predicted {want})"), flush=True)

    three = [(387, 17), (390, 17), (393, 0)]
    for name, party, n, block in (
            ("two of three", three, 2, False), ("three, two items alike", three, 3, False),
            ("V 0 with the block (3)", three, 0, True),
            ("a repeat of species and item", [(387, 17), (387, 17), (390, 0)], 2, False),
            ("a species twice, items differing", [(387, 17), (387, 0), (390, 17)], 2, False),
            ("a banned species", [(150, 0), (387, 0)], 2, False), ("a banned species, one wanted", [(150, 0), (387, 0)],
                                                                    1, False),
            ("an egg", [(EGG, 390), (387, 0)], 2, False), ("four different", [(387, 1), (390, 2), (393, 3), (396, 0)],
                                                         4, False)):
        want = predicted(party, 3 if n == 0 else n)
        check(f"477 1 {n}: {name}", ran(nds, party, n, block), want)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
