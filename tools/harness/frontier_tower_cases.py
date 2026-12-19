"""The Battle Tower's Frontier command 132 (frontier-scripts.md, The Battle Tower's 132), from the house state of
script_commands.py: the test-bed script's 73 is followed by 475 0 M (and 477 50 P in mode 2), 504 and 708 5. As the
scene's first command, 132, starts, its bytes in RAM are overwritten with a list of 132 cases, each followed by
`61 h v` to copy its result into a field variable, then 1. Checked against the explainer's reading
(tower-work-cases.txt):
- 0x21 gives the battle (W + 0xC, 1); 0x22 then gives 2, adds 1 to W + 0xD and steps the Tower generator once
  (W + 8: x * 0x02E90EDD + 1, from 0); 0x24 gives the streak plus W + 0xD (0 + 1);
- 0x2B gives the mode; 0x2C 2 sets bits 1-2 of W + 0x10;
- 0x37 0 gives 0x61 for a girl, else 0; 0x37 1 gives, in mode 2, row P of overlay 104's table at file offset
  0x11FB4, else 0 (W + 0x12 is 0); 0x37 2 gives P;
- 0x23 gives 0 at battle 2, and 1 with W + 0xC written to 8 first, setting bit 0 of W + 0x10;
- 0x64 gives 0 with a block.
About 1 min. usage: run.sh frontier_tower_cases.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import frontier_flow as ff  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

TOWER_SCENE, TOWER, SET_PARTNER, CASE, COPY, END = 5, 475, 477, 132, 61, 1
FIELD_SYSTEM, WORK = 0x80, 0xAC
LOOKS_AT = 0x11FB4
OUT = 0x4050


def looks(rom: bytes) -> list[int]:
    ovt, = struct.unpack_from("<I", rom, 0x50)
    entry = struct.unpack_from("<8I", rom, ovt + 32 * ff.OVERLAY)
    fat, = struct.unpack_from("<I", rom, 0x48)
    start, _ = struct.unpack_from("<II", rom, fat + 8 * entry[6])
    return [struct.unpack_from("<H", rom, start + LOOKS_AT + 2 * k)[0] for k in range(8)]


def program(cases: list[tuple[int, int]]) -> bytes:
    out = b""
    for i, (s, v) in enumerate(cases):
        out += words(CASE, s, v, 0x8000 + i % 8, COPY, OUT + i, 0x8000 + i % 8)
    return out + words(END)


def ran(nds: Nds, by: dict, mode: int, partner: int, cases: list, battle: int | None = None) -> tuple[list, dict]:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {"fs": None, "done": False}

    def on73(addr, size):
        if got["fs"] is not None:
            return
        got["fs"] = nds.u32(nds.register("r0") + FIELD_SYSTEM)
        pre = words(TOWER, 0, mode) + (words(SET_PARTNER, 50, partner, 0x8004) if mode == 2 else b"")
        nds.write(nds.u32(nds.register("r0") + 8) + 2, pre + words(ff.CLOSE_MAP, ff.FRONTIER) + bytes([TOWER_SCENE]) +
                  words(ff.END))

    def on132(addr, size):
        if got["done"]:
            return
        got["done"] = True
        ctx = nds.register("r0")
        pc = next(a for a in (nds.u32(ctx + 4 * k) for k in range(16))
                  if 0x02000000 <= a < 0x02400000 and nds.u16(a - 2) == CASE)
        nds.write(pc - 2, program(cases))
        if battle is not None:
            nds.write(nds.u32(got["fs"] + WORK) + 0xC, bytes([battle]))

    at132 = next(a for a, k in by.items() if k == CASE)
    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", at132, on132)
    nds.hold("a")
    for f in range(120):
        if f == 4:
            nds.hold()
        nds.run(1)
    nds.hook("exec", sc.handler(nds, 73), None)
    nds.hook("exec", at132, None)
    w = nds.u32(got["fs"] + WORK)
    block = {"battle": nds.u8(w + 0xC), "won": nds.u8(w + 0xD), "flags": nds.u8(w + 0x10), "random": nds.u32(w + 8)}
    return [nds.u16(sc.variable(OUT + i)) for i in range(len(cases))], block


def main() -> int:
    rom = Path(sys.argv[1]).read_bytes()
    by = ff.handlers(rom)
    table = looks(rom)
    print("partner looks", table)
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    cases = [(0x21, 0), (0x22, 0), (0x24, 0), (0x2B, 0), (0x2C, 2), (0x37, 0), (0x37, 1), (0x37, 2), (0x23, 0),
             (0x64, 0)]
    for mode, partner in ((0, 0), (1, 0), (2, 2)):
        got, block = ran(nds, by, mode, partner, cases)
        want = [1, 2, 1, mode, None, 0, table[partner] if mode == 2 else 0, partner, 0, 0]
        check(f"mode {mode}: the results", [g if w is not None else None for g, w in zip(got, want)], want)
        check(f"mode {mode}: the block", block,
              {"battle": 2, "won": 1, "flags": partner << 5 | 2 << 1, "random": 1})
    got, block = ran(nds, by, 0, 0, [(0x23, 0)], battle=8)
    check("0x23 at battle 8", (got, block["flags"] & 1), ([1], 1))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
