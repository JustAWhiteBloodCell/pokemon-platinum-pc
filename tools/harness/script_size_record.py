"""Commands 449 and 450, Route 222's size record (script-commands/400-499.md, Commands 449-452), from the house state
of script_commands.py: as the test-bed script's 73 starts, the field generator is pinned, variable 0x4035 (the record)
is written R, and the script after 73 rewritten to a gift (150) of a Remoraid (223), then `449 0x8000 0` and a cry of
0x8000, or `450 0` and a cry of 0x4035. The prediction: the member's key s from its personality and IVs, the size
table read from overlay 5 (RAM 0x021FF508, 16 rows of add, div, min, padding), the species' height from
zukan_data.narc member 0, each length in tenths of an inch; 449 gives 1 when the member's equals the record's, 2 when
larger, 0 when smaller. Checked: 449 for records at, around and far from the member's key, and 65300 and 65450,
which take the last row with a negative offset; 450 writes the member's
key into 0x4035.
usage: run.sh script_size_record.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import battle_turns as bt  # noqa: E402
import ndsfs  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

GIVE, COMPARE, RECORD_IT, CRY = 150, 449, 450, 76
REMORAID, LEVEL = 223, 20
RECORD = 0x4035
TABLE, ROWS = 0x021FF508, 16
LISTS = "application/zukanlist/zkn_data/zukan_data.narc"
IV_WORD = 0x10  # in block B, the IVs at bits 0, 5, ... 25


def member(nds: Nds) -> tuple:
    e = nds.read(bt.PARTY, bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", e)
    s = bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)
    b = 16 * bt.ORDERS[(pid >> 13 & 31) % 24].index("B")
    ivs = s[b + IV_WORD // 2] | s[b + IV_WORD // 2 + 1] << 16
    return pid, [(ivs >> 5 * i) & 31 for i in range(6)]


def key(pid: int, iv: list) -> int:
    p = pid & 0xFFFF
    hp, atk, de, spe, spa, spd = [v & 15 for v in iv]
    hi = ((atk ^ de) * hp) ^ (p & 0xFF)
    lo = ((spd ^ spa) * spe) ^ (p >> 8)
    return (hi * 256 + lo) & 0xFFFF


def tenths(s: int, height: int, table: list) -> int:
    row = next((i - 1 for i in range(1, 15) if s < table[i][2]), 15)
    add, div, low = table[row]
    q = s - low
    q = abs(q) // div * (1 if q >= 0 else -1)  # truncating, as signed division does
    mm = height * (add + q)
    mm = abs(mm) // 10 * (1 if mm >= 0 else -1)
    return (mm * 1000 // 254 + 5) // 10


def ran(nds: Nds, record: int, tail: bytes, shown: int) -> tuple:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {}

    def on73(addr, size):
        nds.pin_rng(3)
        nds.write(sc.variable(RECORD), struct.pack("<H", record))
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(GIVE, REMORAID, LEVEL, 0, 0x800C) + tail + words(CRY, shown, 0, 2))

    def oncry(addr, size):
        if "cry" not in got:
            got["cry"] = nds.register("r0")
            got["member"] = member(nds)
            got["table"] = [struct.unpack_from("<4H", nds.read(TABLE + 8 * i, 8))[:3] for i in range(ROWS)]

    hooks = {sc.handler(nds, 73): on73, sc.CRY: oncry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(40):
        if f == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    return got["cry"], got["member"], got["table"]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False)
    rom = ndsfs.Rom(Path(sys.argv[1]).read_bytes())
    ids = {path: i for i, path in rom.names.items()}
    height = struct.unpack_from("<I", ndsfs.Narc(rom.file(ids[LISTS])).member(0), 4 * REMORAID)[0]
    failed = False
    written, (pid, iv), table = ran(nds, 0, words(RECORD_IT, 0), RECORD)
    mine = key(pid, iv)
    print(f"Remoraid: personality {pid:#x}, IVs {iv}, key {mine}, height {height}; table {table}", flush=True)
    ok = written == mine
    failed |= not ok
    print(f"{'ok' if ok else 'FAILED'}: 450 wrote {written}, want {mine}", flush=True)
    t_mine = tenths(mine, height, table)
    for record in sorted({0, 0x8200, max(mine - 40, 0), max(mine - 1, 0), mine, min(mine + 1, 0xFFFF),
                          min(mine + 40, 0xFFFF), 65300, 65450, 0xFFFF}):
        t = tenths(record, height, table)
        want = 1 if t_mine == t else 2 if t_mine > t else 0
        gave, _, _ = ran(nds, record, words(COMPARE, 0x8000, 0), 0x8000)
        ok = gave == want
        failed |= not ok
        print(f"{'ok' if ok else 'FAILED'}: record {record} ({t} tenths) against {mine} ({t_mine}): 449 gave {gave}, "
              f"want {want}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
