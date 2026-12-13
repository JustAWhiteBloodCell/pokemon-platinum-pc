"""Command 292's operands (script-commands/200-299.md, Command 292), as script_wildbattle.py runs 701: the test-bed
script after 73 is rewritten to `40 0x8004 425; 40 0x8005 0x10F; 292 0x8004 0x8005`, and to `292 425 0x10F` with
plain numbers. Checked: the battle's wild Pokémon (battler 1, battle_force.py's layout: species +0, level +0x34) is
species 425 at level 15 both times, so both operands are values and the level is the low byte, as for 701. The
explainer read the two handlers as the same but for one setup bit (+ 0x18C bit 8, set by 701 only). About 1 min.
usage: run.sh script_wildbattle_292.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from battle_force import BATTLERS, BATTLER_SIZE  # noqa: E402
from nds import Nds  # noqa: E402

SPECIES, LEVEL_WORD, LEVEL = 425, 0x10F, 15
LEVEL_AT = 0x34


def main() -> int:
    failed = 0
    nds = Nds(sys.argv[1], jit=False)
    for name, patch in (("variables", sc.words(40, 0x8004, SPECIES, 40, 0x8005, LEVEL_WORD, 292, 0x8004, 0x8005)),
                        ("numbers", sc.words(292, SPECIES, LEVEL_WORD))):
        sc.patched(nds, patch)
        foe = nds.read(BATTLERS + BATTLER_SIZE, BATTLER_SIZE)
        species, level = struct.unpack_from("<H", foe)[0], foe[LEVEL_AT]
        ok = species == SPECIES and level == LEVEL
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} 292 with {name}: species {species}, level {level}", flush=True)
    nds.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
