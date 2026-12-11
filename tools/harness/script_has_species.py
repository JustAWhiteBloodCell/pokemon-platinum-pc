"""Command 610, whether the party holds a species (script-commands/600-699.md, Command 610), from the house state of
script_commands.py: as the test-bed script's 73 starts, the script after 73 is rewritten to gifts (150), `610 S
0x800C` and a cry of 0x800C plus 1 (0x800C at 7 first). Checked, each from a fresh load:
- with Turtwig (387) and Piplup (390) in the party, S 390 and S 387 give 1, S 25 gives 0; with no gift, 0;
- S is a value: 0x8004 holding 390 gives 1;
- the cry comes a frame after 610.
The explainer named the routine. About 30 s. usage: run.sh script_has_species.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

GIVE, HAS, SET, ADD, CRY = 150, 610, 40, 38, 76
TURTWIG, PIPLUP, PIKACHU = 387, 390, 25


def ran(nds: Nds, gifts: tuple, species: int, through: int | None = None) -> tuple | None:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, frame = {}, [0]

    def on73(addr, size):
        given = b"".join(words(GIVE, s, 5, 0, 0x800D) for s in gifts)
        operand = species if through is None else through
        setup = words(SET, 0x800C, 7) + (words(SET, through, species) if through is not None else b"")
        nds.write(nds.u32(nds.register("r0") + 8) + 2,
                  given + setup + words(HAS, operand, 0x800C, ADD, 0x800C, 1, CRY, 0x800C, 0, 2))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, HAS): lambda a, n: got.setdefault("at", frame[0]),
             sc.CRY: lambda a, n: got.setdefault("cry", (frame[0], nds.register("r0") - 1))}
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
    return (got["cry"][1], got["cry"][0] - got["at"]) if "cry" in got and "at" in got else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    party = (TURTWIG, PIPLUP)
    cases = [("390", party, PIPLUP, None, 1), ("387", party, TURTWIG, None, 1), ("25", party, PIKACHU, None, 0),
             ("390, no party", (), PIPLUP, None, 0), ("0x8004 holding 390", party, PIPLUP, 0x8004, 1)]
    for name, gifts, species, through, want in cases:
        got = ran(nds, gifts, species, through)
        ok = got == (want, 1)
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 610 {name}: {got}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
