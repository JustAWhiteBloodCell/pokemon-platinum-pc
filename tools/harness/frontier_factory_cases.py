"""The Battle Factory's Frontier command 103 (frontier-factory.md, 103's cases), from the house state of
script_commands.py: the test-bed script runs 504 and 708 3 (the Factory's scene) with 0x40B8 the mode, 0x40B9 and
0x4003 at 0. As the scene's first 103 starts, its bytes in RAM are overwritten with 103 19, 93 0 (a new set, the field
LCG pinned) and a list of 103 cases, each followed by `61 h v` to copy its result R into a field variable, then 1. Each
result is checked against the explainer's reading (factory-cmds.txt part 1), the work block W from 93's first
argument:
- 0 A: W + 7 := A; 4 gives the streak W + 0xC, which 5 raises by 1; 23 gives the battle W + 6, which 14 raises;
- 15 A: the species of foe A (its set's); 16 A B: move B of foe A; 18: the type most of the foes' types are, or 0xFF
  when none is twice (pl_personal bytes 6 and 7);
- 19: sets cleared (0); 20 A: the look of trainer W + 0x18[W + 6 + 7 A] by its class (the class-look table at
  overlay 104 + 0x115B8, 3 when absent); 28: 1 in modes 2 and 3; 29: the mode;
- 35: the battle points for the set, byte 0 of overlay 104 + 0x11D54 in modes 0 and 1 (20 in mode 0 at streak 21);
  36: W + 8 raised by 1; 37: 0, 1 when the streak is 20 in mode 0, 2 at 48; 41: W + 0xB, then W + 0xB := 1.
About 2 min. usage: run.sh frontier_factory_cases.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import frontier_factory_set as fs  # noqa: E402
import frontier_flow as ff  # noqa: E402
import frontier_tower_team as ft  # noqa: E402
import script_commands as sc  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

CASE, NEW_SET, COPY, END, SCENE, FACTORY = 103, 93, 61, 1, 708, 3
OUT = 0x4050
LOOKS, BATTLE_POINTS = 0x115B8, 0x11D54
SEED = 0x12345678


def overlay104(rom: bytes) -> bytes:
    ovt, = struct.unpack_from("<I", rom, 0x50)
    entry = struct.unpack_from("<8I", rom, ovt + 32 * ff.OVERLAY)
    fat, = struct.unpack_from("<I", rom, 0x48)
    start, end = struct.unpack_from("<II", rom, fat + 8 * entry[6])
    return rom[start:end]


def program(cases: list[tuple[int, int, int]]) -> bytes:
    # The 103 being run reads its operands from the start: a case 19 first, then the new set.
    out = words(CASE) + bytes([19, 0, 0]) + words(0x8007, NEW_SET, 0)
    for i, (s, a, b) in enumerate(cases):
        r = 0x8000 + i % 8
        out += words(CASE) + bytes([s, a, b]) + words(r, COPY, OUT + i, r)
    return out + words(END)


def ran(nds: Nds, by: dict, mode: int, cases: list, streak: int | None = None) -> tuple[list, dict]:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {"on": False, "done": False, "w": None}

    def on73(addr, size):
        if got["on"]:
            return
        got["on"] = True
        for v, x in ((0x40B8, mode), (0x40B9, 0), (0x4003, 0)):
            nds.w16(sc.variable(v), x)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(504, SCENE) + bytes([FACTORY]) + words(END))

    def on103(addr, size):
        if got["done"]:
            return
        got["done"] = True
        ctx = nds.register("r0")
        pc = next(a for a in (nds.u32(ctx + 4 * k) for k in range(16))
                  if 0x02000000 <= a < 0x02400000 and nds.u16(a - 2) == CASE)
        nds.write(pc - 2, program(cases))

    def new_set(addr, size):
        if got["w"] is None:
            got["w"] = nds.register("r0")
            nds.pin_rng(SEED)
            if streak is not None:
                nds.w16(got["w"] + 0xC, streak)

    hooks = {sc.handler(nds, 73): on73, next(a for a, k in by.items() if k == CASE): on103, fs.NEW_SET: new_set}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(160):
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    w = got["w"]
    if w is None:
        raise RuntimeError(f"93 did not run: {got}")
    block = {"w7": nds.u8(w + 7), "trades": nds.u16(w + 8), "wb": nds.u8(w + 0xB),
             "trainers": list(struct.unpack("<14H", nds.read(w + fs.TRAINERS, 28))),
             "foes": list(struct.unpack("<3H", nds.read(w + fs.FOES, 6)))}
    return [nds.u16(sc.variable(OUT + i)) for i in range(len(cases))], block


def main() -> int:
    raw = Path(sys.argv[1]).read_bytes()
    rom = Rom(raw)
    data = ft.Data(rom)
    personal = Narc(rom.file({p: i for i, p in rom.names.items()}["poketool/personal/pl_personal.narc"]))
    ov = overlay104(raw)
    looks = {struct.unpack_from("<H", ov, LOOKS + 4 * k)[0]: struct.unpack_from("<H", ov, LOOKS + 4 * k + 2)[0]
             for k in range(0x40)}
    points = ov[BATTLE_POINTS]
    by = ff.handlers(raw)
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}" + ("" if ok else f" (predicted {want})"), flush=True)

    def species(s):
        return struct.unpack_from("<H", data.sets[s], 0)[0] & 0x7FF

    cases = [(0, 5, 0), (4, 0, 0), (5, 0, 0), (4, 0, 0), (23, 0, 0), (14, 0, 0), (23, 0, 0), (15, 1, 0), (16, 2, 3),
             (18, 0, 0), (19, 0, 0), (20, 0, 0), (28, 0, 0), (29, 0, 0), (35, 0, 0), (36, 0, 0), (37, 0, 0),
             (41, 0, 0), (41, 0, 0)]
    for mode in (0, 1):
        got, block = ran(nds, by, mode, cases)
        foes = block["foes"]
        counts = {}
        for s in foes:
            p = personal.member(species(s))
            for t in {p[6], p[7]}:
                counts[t] = counts.get(t, 0) + 1
        top = max(counts.values())
        common = min(t for t, c in counts.items() if c == top) if top > 1 else 0xFF
        cls = data.trainers[block["trainers"][1]][0]
        move = struct.unpack_from("<H", data.sets[foes[2]], 2 + 2 * 3)[0]
        want = [None, 0, None, 1, 0, 1, 1, species(foes[1]), move, common,
                0, looks.get(cls, 3), 1 if mode >= 2 else 0, mode, points, None, 0, 0, 1]
        check(f"mode {mode}: the results", [g if w is not None else None for g, w in zip(got, want)], want)
        check(f"mode {mode}: W + 7, trades, W + 0xB", (block["w7"], block["trades"], block["wb"]), (5, 1, 1))
    for streak, want in ((20, [1, points]), (21, [0, 20]), (48, [2, points])):
        got, _ = ran(nds, by, 0, [(37, 0, 0), (35, 0, 0)], streak=streak)
        check(f"mode 0 at streak {streak}: 37, 35", got, want)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
