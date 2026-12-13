"""Command 636 (script-commands/600-699.md), the Amity Square stroll's TV record, from the house state with the
test-bed script of script_commands.py: after 73, the case's 636s and a cry. Save section 27 (the section at save +
0x14 + the word at save + 0x2002C + 16 x 27) is read after; its record at +0xB56 is cleared to 0 first.
- 636 0 S: byte +0 becomes 1 and +0x1F 0 (party member S's species and name go at +2 and +8 by the explainer's
  reading; the house state has no party, so they stay 0 here);
- 636 1 V: +0x1F becomes 1 and the halfword at +0x22 V;
- 636 2 V: +0x1F becomes 2 and the byte at +0x20 V.
About 1 min. usage: run.sh script_amity_record.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

STROLL, SET_NUMBER = 636, 40
SAVE = 0x0227E1B0 - 0x14
RECORD, SIZE = 0xB56, 0x30


def ran(nds: Nds, script: bytes) -> tuple[bytes, list]:
    got = {}

    def before(n: Nds):
        got["section"] = SAVE + 0x14 + n.u32(SAVE + 0x2002C + 16 * 27)

    log = sc.patched(nds, words(SET_NUMBER, 0x8004, 0) + script + words(76, 0x8004, 0, 2), before=lambda n: (
        before(n), n.write(got["section"] + RECORD, bytes(SIZE))))
    return nds.read(got["section"] + RECORD, SIZE), [e for e in log if e[0] == "cry"]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    failed = False

    def check(name, ok, got):
        nonlocal failed
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: {name}: {got}", flush=True)

    rec, cries = ran(nds, words(STROLL, 0, 0))
    # The house state's party is empty, so the member's fields read as 0.
    check("mode 0: +0 1, +0x1F 0", rec[0] == 1 and rec[0x1F] == 0, rec[:0x24].hex())
    rec, cries = ran(nds, words(STROLL, 0, 0, STROLL, 1, 0x1A2))
    check("mode 1: +0x1F 1, +0x22 the value", rec[0x1F] == 1 and struct.unpack_from("<H", rec, 0x22)[0] == 0x1A2 and rec[0] == 1,
          rec[:0x24].hex())
    rec, cries = ran(nds, words(STROLL, 2, 7))
    check("mode 2 alone: +0x1F 2, +0x20 the value, +0 left 0", rec[0x1F] == 2 and rec[0x20] == 7 and rec[0] == 0,
          rec[:0x24].hex())
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
