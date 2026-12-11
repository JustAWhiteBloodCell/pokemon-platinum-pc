"""Command 641, a party member's contest condition (script-commands/600-699.md, Command 641), from the house state of
script_commands.py: the test-bed script after 73 is rewritten to two gifts (`150 387 5 0 0x800D`, `150 390 5 0
0x800D`), `641 slot n 0x800C` and a cry of 0x800C; while 641 runs, the game's party-field getter (0x02074470) is
hooked. Checked, each from a fresh load:
- `641 0 0`, `641 0 4` and `641 1 2` call the getter once, with party entry `slot` (the party's section + 8 + 0xEC x
  slot) and field 0x13 + n, and the cry gets 0, a new Pokémon's condition;
- with the getter's field changed to 5 (the species) as it is called, `641 0 1` gives 387 and `641 1 3` gives 390: the
  variable gets what the getter returns;
- the cry comes in 641's frame.
That fields 0x13-0x17 are cool, beauty, cute, smart and tough is the explainer's reading. About 1 min. usage:
run.sh script_condition.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
PARTY, PARTY_FIRST, PARTY_ENTRY = 2, 8, 0xEC  # the save section, its first entry and an entry's size
GETTER, FIRST_CONDITION, SPECIES = 0x02074470, 0x13, 5
GIVE, CONDITION, CRY, GIVEN, ANSWER = 150, 641, 76, 0x800D, 0x800C
GIFTS = (387, 390)


def ran(nds: Nds, slot: int, n: int, field=None) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame, inside = {"calls": []}, [0], [False]

    def on73(addr, size):
        gifts = b"".join(words(GIVE, species, 5, 0, GIVEN) for species in GIFTS)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, gifts + words(CONDITION, slot, n, ANSWER, CRY, ANSWER, 0, 2))

    def on641(addr, size):
        inside[0] = True
        got["cmd"] = frame[0]

    def on_getter(addr, size):
        if inside[0]:
            got["calls"].append((nds.register("r0"), nds.register("r1")))
            if field is not None:
                nds.set_register("r1", field)

    def on_cry(addr, size):
        inside[0] = False
        got.setdefault("cry", (frame[0], nds.register("r0")))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, CONDITION): on641, GETTER: on_getter, sc.CRY: on_cry}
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
    got["party"] = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * PARTY) + PARTY_FIRST
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for slot, n, field, want in ((0, 0, None, 0), (0, 4, None, 0), (1, 2, None, 0), (0, 1, SPECIES, GIFTS[0]),
                                 (1, 3, SPECIES, GIFTS[1])):
        got = ran(nds, slot, n, field)
        entry = got["party"] + PARTY_ENTRY * slot
        ok = got["calls"] == [(entry, FIRST_CONDITION + n)] and got.get("cry") == (got.get("cmd"), want)
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 641 {slot} {n} (field {field}): {got} (want {want})", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
