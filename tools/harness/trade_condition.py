"""Whether 641 reads a traded Pokémon's contest values (script-commands/600-699.md, Command 641; trade.md, the record): from the
house state as script_trade.py, the test-bed script after 73 is rewritten to `150 387 17 0 0x800C; 550 T; 553 0`,
then `641 0 n 0x4000+n` for n 0-4 and `2`. The five variables are compared with trade record T's contest values
(+0x24-0x34 of fld_trade.narc member T). Checked for each record T 0-3, each in its own process (one emulator a
process); only record 1 has values other than 0. About 4 minutes. usage: run.sh trade_condition.py ROM [T]
"""
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "re"))
import script_commands as sc  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

TRADES = "fielddata/pokemon_trade/fld_trade.narc"
CONTEST, CONDITIONS = 0x24, 5
FIRST, UNSET = 0x4000, 0x1234
FRAMES = 30 + 2825 + 74 + 200  # the trade demo and back to the field (script_trade.py), and some


def run(rom: str, trade: int) -> list[int]:
    nds = Nds(rom, jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    for n in range(CONDITIONS):
        nds.write(sc.variable(FIRST + n), sc.words(UNSET))
    script = sc.words(150, 387, 17, 0, 0x800C) + struct.pack("<HB", 550, trade) + sc.words(553, 0)
    script += b"".join(sc.words(641, 0, n, FIRST + n) for n in range(CONDITIONS)) + sc.words(2)
    nds.hook("exec", sc.handler(nds, 73), lambda a, s: nds.write(nds.u32(nds.register("r0") + 8) + 2, script))
    nds.hold("a")
    for f in range(FRAMES):
        if f == 4:
            nds.hold()
        nds.run(1)
    out = [nds.u16(sc.variable(FIRST + n)) for n in range(CONDITIONS)]
    nds.close()
    return out


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    ids = {p: i for i, p in rom.names.items()}
    narc = Narc(rom.file(ids[TRADES]))
    if len(sys.argv) > 2:
        t = int(sys.argv[2])
        want = list(narc.member(t)[CONTEST:CONTEST + 4 * CONDITIONS:4])
        got = run(sys.argv[1], t)
        print(f"{'ok  ' if got == want else 'FAIL'} trade {t}: 641 gave {got}, the record has {want}", flush=True)
        return 0 if got == want else 1
    failed = 0
    for t in range(narc.count):
        failed += subprocess.run([sys.executable, __file__, sys.argv[1], str(t)]).returncode != 0
    return 1 if failed else 0

if __name__ == "__main__":
    sys.exit(main())
