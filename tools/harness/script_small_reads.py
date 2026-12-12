"""Commands 488, 823, 631 and 737, four reads (script-commands/400-499.md, Command 488; 800-899.md, Command 823;
600-699.md, Command 631; 700-799.md, Command 737), from the house state of script_commands.py as
script_dex_rating.py runs 291: as the test-bed script's 73 starts, the Pokédex's seen bits and saved variables are set
for the case, and the script after 73 is rewritten to the command and a cry of its variable plus 1. Checked, each from
a fresh load:
- 488: 209 regional species seen gives 0, all 210 give 1, each 18 frames on (it counts as 291 does);
- 823 490 (Manaphy, as file 456): 0 unseen, 1 seen; 823 1 with only 490 seen: 0;
- 631: variable 0x4041's value (0, then 1234);
- 737 I for I 0-11: the table's entries (printed), and 737 0x40AB reads the variable;
- the others in the command's frame.
About 3 min. usage: run.sh script_small_reads.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import script_commands as sc  # noqa: E402
import script_dex_rating as dr  # noqa: E402
import script_party_dex as pd  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402


def answer(nds, patch, command, seen=(), variables=None):
    def at73(n):
        n.write(dr.SEEN, dr.bits(seen))
        for v, x in (variables or {}).items():
            n.write(sc.variable(v), struct.pack("<H", x))
    log = pd.ran(nds, patch + pd.to_cry(0x8004), command, at73=at73, frames=30)
    cries = [e for e in log if e[0] == "cry"]
    start = next((e[1] for e in log if e[0] == command), None)
    return (cries[0][2] - 1, cries[0][1] - start) if cries and start is not None else (None, None)


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    rom = Rom(Path(sys.argv[1]).read_bytes())
    ids = {path: i for i, path in rom.names.items()}
    member = Narc(rom.file(ids["poketool/pl_pokezukan.narc"])).member(0)
    numbers = struct.unpack(f"<{len(member) // 2}H", member)
    regional = [s for s in range(1, 494) if s < len(numbers) and numbers[s] != 0]
    failed = 0

    def check(name, got, want):
        nonlocal failed
        failed += got != want
        print(f"{'ok  ' if got == want else 'FAIL'} {name}: {got}", flush=True)

    check("488, 209 seen", answer(nds, words(488, 0x8004), 488, regional[:209]), (0, 18))
    check("488, 210 seen", answer(nds, words(488, 0x8004), 488, regional), (1, 18))
    check("823 490 unseen", answer(nds, words(823, 490, 0x8004), 823), (0, 0))
    check("823 490 seen", answer(nds, words(823, 490, 0x8004), 823, [490]), (1, 0))
    check("823 1, 490 seen", answer(nds, words(823, 1, 0x8004), 823, [490]), (0, 0))
    check("631, 0x4041 at 0", answer(nds, words(631, 0x8004), 631, variables={0x4041: 0}), (0, 0))
    check("631, 0x4041 at 1234", answer(nds, words(631, 0x8004), 631, variables={0x4041: 1234}), (1234, 0))
    table = [answer(nds, words(737, i, 0x8004), 737)[0] for i in range(12)]
    print("     737 table", table, flush=True)
    check("737 0x40AB at 3", answer(nds, words(737, 0x40AB, 0x8004), 737, variables={0x40AB: 3})[0], table[3])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
