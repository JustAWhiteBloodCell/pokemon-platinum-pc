"""Operands past the variables (game-scripts.md, Values; O174), from the house state of script_commands.py: as the
test-bed script's 73 starts, the script after 73 is rewritten to the case's commands and a cry. The value reader
(0x0203F150) gives a variable for the temporaries 0x8000-0x800D and, by the explainer's reading, the id itself for
0x800E and up, where its lookup ends. Checked, each from a fresh load, through two commands that take values:
- `76 V 0` (the cry, whose species is a value): V 0x800D holding 0x77 cries 0x77; V 0x800E, 0x9000, 0xC000 and
  0xFFFE cry those numbers;
- `40 0x8004 1`, `38 0x8004 V` and a cry of 0x8004: V 0x800E gives 0x800F and V 0xFFFE gives 0xFFFF.
About 1 min. usage: run.sh script_plain_values.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

LAST_TEMPORARY = 0x800D


def cried(nds: Nds, patch: bytes) -> int | None:
    """The first cry's argument after `patch`."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = []

    def on73(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(40, LAST_TEMPORARY, 0x77) + patch + words(2))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.append(nds.register("r0"))}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(30):
        if f == 4:
            nds.hold()
        nds.run(1)
        if got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got[0] if got else None


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    cases = [(f"cry {v:#x}", words(76, v, 0), want) for v, want in
             ((LAST_TEMPORARY, 0x77), (0x800E, 0x800E), (0x9000, 0x9000), (0xC000, 0xC000), (0xFFFE, 0xFFFE))]
    cases += [(f"1 add {v:#x}", words(40, 0x8004, 1, 38, 0x8004, v, 76, 0x8004, 0), want) for v, want in
              ((0x800E, 0x800F), (0xFFFE, 0xFFFF))]
    for name, patch, want in cases:
        got = cried(nds, patch)
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got if got is None else hex(got)}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
