"""Command 792's operands (script-commands/700-799.md, Command 792), as script_wildbattle.py does for 701, from the
house state of
script_commands.py: the test-bed script after 73 is rewritten to `40 0x8004 492; 40 0x8005 0x11E; 792 0x8004 0x8005`.
Checked: the battle's wild Pokémon (battler 1, battle_force.py's layout: species +0, level +0x34) is species 492 at
level 30, so both operands are values and the level is the low byte. About 30 s.
usage: run.sh script_wild_special.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from battle_force import BATTLERS, BATTLER_SIZE  # noqa: E402
from nds import Nds  # noqa: E402

SPECIES, LEVEL_WORD, LEVEL = 492, 0x11E, 30
LEVEL_AT = 0x34


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    sc.patched(nds, sc.words(40, 0x8004, SPECIES, 40, 0x8005, LEVEL_WORD, 792, 0x8004, 0x8005))
    foe = nds.read(BATTLERS + BATTLER_SIZE, BATTLER_SIZE)
    nds.close()
    species, level = struct.unpack_from("<H", foe)[0], foe[LEVEL_AT]
    ok = species == SPECIES and level == LEVEL
    print(f"{'ok  ' if ok else 'FAIL'} 792 with variables: species {species}, level {level}", flush=True)
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
