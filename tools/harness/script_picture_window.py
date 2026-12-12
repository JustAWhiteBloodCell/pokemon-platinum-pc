"""Command 520, a Pokémon's picture in a window (script-commands/500-599.md, Command 520), from the house state of
script_commands.py, as script_spear_pillar.py runs a command: the test-bed script after 73 is rewritten to
`40 0x800C 7`, `520 S F` and a cry of 0x800C, and both save blocks are compared before and after. Checked, each from a
fresh load:
- `520 481 0` (Mesprit, as zone 313's script) sets only its seen bit (bit 0 of section 7 + 0x80);
- `520 488 1` (Cresselia, as zone 261's) sets its seen bit and its two gender bits (+ 0x80, + 0xC0 and + 0x100, bit
  7 each: female);
- no other byte of the save blocks changes, and the cry comes 7 frames after 520;
- with 521 after 520 (the explainer reads that it closes the window), the cry comes 8 frames after 520: 521 goes on
  at the next frame.
About 30 s. usage: run.sh script_picture_window.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_spear_pillar as sp  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PICTURE = 520
MESPRIT, CRESSELIA = 481, 488
WAIT = 7
CLOSE = 521


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    wants = {MESPRIT: {"dex+0x80": (0, 1)},
             CRESSELIA: {"dex+0x80": (0, 0x80), "dex+0xc0": (0, 0x80), "dex+0x100": (0, 0x80)}}
    for species, form in ((MESPRIT, 0), (CRESSELIA, 1)):
        g = sp.run(nds, words(PICTURE, species, form), PICTURE)
        check(f"520 {species} {form}: the seen and gender bits, 7 frames",
              g is not None and g["frames"] == WAIT and g["changed"] == wants[species], g and (g["frames"], g["changed"]))
    g = sp.run(nds, words(PICTURE, MESPRIT, 0, CLOSE), PICTURE)
    check("520 then 521: 8 frames", g is not None and g["frames"] == WAIT + 1, g and g["frames"])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
