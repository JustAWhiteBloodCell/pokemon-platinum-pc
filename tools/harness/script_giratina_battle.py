"""Command 793, the Distortion World's Giratina battle (script-commands/700-799.md, Command 793), as
script_wild_special.py runs 792, from the house state of script_commands.py: the test-bed script after 73 is
rewritten to `40 0x8004 487; 40 0x8005 0x12F; 793 0x8004 0x8005`, and the battle's foe (battler 1, battle_force.py's
layout: species + 0, ability + 0x27, level + 0x34) is read. Checked:
- 793: species 487 at level 47 (both values, the level the low byte), ability 26 (Levitate): the Origin form;
- 792 with the same operands: ability 46 (Pressure), the Altered form.
About 1 min. usage: run.sh script_giratina_battle.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from battle_force import BATTLERS, BATTLER_SIZE  # noqa: E402
from nds import Nds  # noqa: E402

GIRATINA, LEVEL_WORD, LEVEL = 487, 0x12F, 47
ABILITY_AT, LEVEL_AT = 0x27, 0x34
LEVITATE, PRESSURE = 26, 46


def foe(nds: Nds, command: int) -> tuple:
    sc.patched(nds, sc.words(40, 0x8004, GIRATINA, 40, 0x8005, LEVEL_WORD, command, 0x8004, 0x8005))
    b = nds.read(BATTLERS + BATTLER_SIZE, BATTLER_SIZE)
    return struct.unpack_from("<H", b)[0], b[LEVEL_AT], b[ABILITY_AT]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = 0
    for command, want in ((793, (GIRATINA, LEVEL, LEVITATE)), (792, (GIRATINA, LEVEL, PRESSURE))):
        got = foe(nds, command)
        failed += got != want
        print(f"{'ok  ' if got == want else 'FAIL'} {command}: species, level, ability {got}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
