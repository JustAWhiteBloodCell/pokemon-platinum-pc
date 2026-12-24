"""229's travelling partner (script-commands/200-299.md, Commands 229, 672 and 239), from the house state of
script_commands.py: after the test-bed script's 73 the case's commands are written, all run in one frame, and the battle's
parameter block is read as the trainer loader starts: its type word and the trainers at +0x1C, +0x20 and +0x24. The
companion flag 0x961 and variable 0x403F are written in RAM before the script starts, as each case names them.
Checked, each from a fresh load, for `229 835 836`:
- the flag set and 0x403F 609 before the script: the partner is 609;
- the flag clear before, 354 then 353 before 229, as script file 329's entry 8 has them: 609;
- the flag set before, 354 before 229: none;
- the flag set and 0x403F 609 before, `40 0x403F 608` before 229: 608.
About 20 s. usage: run.sh script_partner.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

BATTLE, SET, CLEAR, PUT, END = 229, 353, 354, 40, 2
COMPANION, PARTNER = 0x961, 0x403F
RILEY, CHERYL, GRUNT_A, GRUNT_B = 609, 608, 835, 836
TWO_FOES, PARTNERED = 0x13, 0x4B
FLAG_AT = sc.BLOCK + 0x240 + COMPANION // 8


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    fight = words(BATTLE, GRUNT_A, GRUNT_B, END)
    for name, flag, before, want in (
            ("the flag set before", True, b"", (PARTNERED, RILEY)),
            ("cleared and set in 229's frame", False, words(CLEAR, SET), (PARTNERED, RILEY)),
            ("cleared in 229's frame", True, words(CLEAR), (TWO_FOES, 0)),
            ("the variable changed in 229's frame", True, words(PUT, PARTNER, CHERYL), (PARTNERED, CHERYL))):

        def ready(nds, flag=flag):
            byte = nds.u8(FLAG_AT) & ~(1 << COMPANION % 8)
            nds.write(FLAG_AT, bytes([byte | flag << COMPANION % 8]))
            nds.w16(sc.variable(PARTNER), RILEY)

        seen = []
        nds.hook("exec", sc.TRAINER_LOADER, lambda a, n: seen.append(
            tuple(nds.u32(nds.register("r0") + k) for k in (0, 0x1C, 0x20, 0x24))))
        sc.patched(nds, before + fight, before=ready)
        nds.hook("exec", sc.TRAINER_LOADER, None)
        ok = seen[:1] == [(want[0], GRUNT_A, want[1], GRUNT_B)]
        failed += not ok
        print(f"\n{'ok  ' if ok else 'FAIL'} {name}: {seen}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
