"""Commands 453, 366, 530 and 619 (script-commands/400-499.md, Command 453; 300-399.md, Command 366; 500-599.md,
Command 530; 600-699.md, Command 619), from the house state of script_commands.py as script_small_reads.py runs its
reads: the script after 73 is rewritten to the command and a cry of its variable plus 1; 150 gives Pokémon first where
a party is needed, 151 an egg. Checked, each from a fresh load:
- 453 sets saved variable 0x4035 to 0x8200;
- 366 with the Day Care's waiting egg (save section 8 + 0x1D8, as script_egg_waiting.py) at 0 and 1: 0 and 1;
- 530 with Turtwig given: slot 0 gives its personality mod 25, slot 1 (past the party) 0, an egg in slot 0 0;
- 619 with 377, 378 and 379 given: 1; with 377 and 378: 0; with 377, 378 and an egg of 379 (151): 1, an egg counting.
About 2 min. usage: run.sh script_small_reads3.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import script_commands as sc  # noqa: E402
import script_egg_waiting as ew  # noqa: E402
import script_party_dex as pd  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SET_VALUE, VALUE = 453, 0x4035
WANT = 0x8200


def gift(species: int) -> bytes:
    return words(150, species, 5, 0, 0x800C)


def answer(nds, patch, command, at73=None, at_command=None):
    log = pd.ran(nds, patch + pd.to_cry(0x8004), command, at73=at73, at_command=at_command, frames=30)
    cries = [e for e in log if e[0] == "cry"]
    start = next((e[1] for e in log if e[0] == command), None)
    return (cries[0][2] - 1 if cries else None, cries[0][1] - start if cries and start is not None else None,
            any(e[0] == "error" for e in log))


def day_care(egg: int):
    def write(nds):
        nds.write(ew.SAVE + 0x14 + nds.u32(ew.SAVE + 0x2002C + 16 * ew.DAY_CARE) + ew.EGG, struct.pack("<I", egg))
    return write


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        failed += got != want
        print(f"{'ok  ' if got == want else 'FAIL'} {name}: {got}", flush=True)

    pd.ran(nds, words(SET_VALUE) + pd.to_cry(0x8004), SET_VALUE, frames=20)
    check("453", hex(nds.u16(sc.variable(VALUE))), hex(WANT))
    for egg in (0, 1):
        check(f"366, egg word {egg}", answer(nds, words(366, 0x8004), 366, at73=day_care(egg)), (egg, 0, False))
    pid = []
    got = answer(nds, gift(387) + words(530, 0x8004, 0), 530, at_command=lambda n: pid.append(n.u32(bt.PARTY)))
    check("530, Turtwig in slot 0", got, (pid[0] % 25, 0, False))
    check("530, slot 1 past the party", answer(nds, gift(387) + words(530, 0x8004, 1), 530), (0, 0, False))
    check("530, an egg in slot 0", answer(nds, gift(387) + words(530, 0x8004, 0), 530, at_command=pd.egg), (0, 0, False))
    check("619, 377 378 379", answer(nds, gift(377) + gift(378) + gift(379) + words(619, 0x8004), 619), (1, 0, False))
    check("619, 377 378", answer(nds, gift(377) + gift(378) + words(619, 0x8004), 619), (0, 0, False))
    check("619, 377 378 and an egg of 379",
          answer(nds, gift(377) + gift(378) + words(151, 379, 1) + words(619, 0x8004), 619), (1, 0, False))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
