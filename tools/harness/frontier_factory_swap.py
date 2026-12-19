"""The Battle Factory between battles (frontier-factory.md, Between battles), from the house state of
script_commands.py with the Factory's scene started as in frontier_factory_cases.py. The scene's first 103 is
overwritten with 103 19, 93 0 (the LCG pinned to SEED), 99, 102, 103 14, 100 (the LCG pinned to NEXT), 101, 102, then
1. Before 99 the rental answers W + 0x4DC are written as (5, 0, 2); before 101 the swap answers as (1, 2). Checked
against the explainer's reading (factory-battle-setup.txt part 4):
- 99: the set ids at W + 0x4E8 are the rentals' 5, 0 and 2;
- 100: the beaten foe's ids (W + 0x3D2) become the first three of W + 0x254, and three new foe sets are drawn for
  trainer W + 0x18[1] as a new set's, also again on a species or item of the player's three or the beaten three;
- 101: W + 0x4E8[1] := the offered set 2 (the beaten foe's third), the trades W + 8 := 1.
About 1 min. usage: run.sh frontier_factory_swap.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import frontier_factory_cases as fc  # noqa: E402
import frontier_factory_set as fs  # noqa: E402
import frontier_flow as ff  # noqa: E402
import frontier_tower_team as ft  # noqa: E402
import script_commands as sc  # noqa: E402
from ndsfs import Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SEED, NEXT = 0x12345678, 0x0BADF00D
TAKE, FOE_PARTY, NEXT_FOE, SWAP = 99, 102, 100, 101
PICKS, PARTY_SETS = 0x4DC, 0x4E8
# The foes' rows by trainer: (key, lo, hi) of the Level 50 table, the first whose key is above the trainer.
ROWS = [(100, 1, 150), (120, 151, 250), (140, 251, 350), (160, 351, 486), (180, 487, 622), (200, 623, 758),
        (220, 759, 894), (300, 351, 950)]


def program() -> bytes:
    return (words(fc.CASE) + bytes([19, 0, 0]) + words(0x8007, fc.NEW_SET, 0, TAKE, FOE_PARTY, fc.CASE) +
            bytes([14, 0, 0]) + words(0x8007, NEXT_FOE, SWAP, FOE_PARTY, fc.END))


def main() -> int:
    raw = Path(sys.argv[1]).read_bytes()
    data = ft.Data(Rom(raw))
    by = ff.handlers(raw)
    at = {k: a for a, k in by.items()}
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {"on": False, "done": False}

    def on73(addr, size):
        if got["on"]:
            return
        got["on"] = True
        for v in (0x40B8, 0x40B9, 0x4003):
            nds.w16(sc.variable(v), 0)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(504, fc.SCENE) + bytes([fc.FACTORY]) + words(fc.END))

    def on103(addr, size):
        if got["done"]:
            return
        got["done"] = True
        ctx = nds.register("r0")
        pc = next(a for a in (nds.u32(ctx + 4 * k) for k in range(16))
                  if 0x02000000 <= a < 0x02400000 and nds.u16(a - 2) == fc.CASE)
        nds.write(pc - 2, program())

    def new_set(addr, size):
        if "w" not in got:
            got["w"] = nds.register("r0")
            nds.pin_rng(SEED)

    def on99(addr, size):
        nds.write(got["w"] + PICKS, struct.pack("<3H", 5, 0, 2))
        got["set"] = {"rentals": list(struct.unpack("<6H", nds.read(got["w"] + fs.RENTALS, 12))),
                      "foes": list(struct.unpack("<3H", nds.read(got["w"] + fs.FOES, 6)))}

    def on100(addr, size):
        nds.pin_rng(NEXT)

    def on101(addr, size):
        got["before"] = {"party sets": list(struct.unpack("<3H", nds.read(got["w"] + PARTY_SETS, 6))),
                         "offer": list(struct.unpack("<3H", nds.read(got["w"] + fs.RENTALS, 6))),
                         "foes": list(struct.unpack("<3H", nds.read(got["w"] + fs.FOES, 6)))}
        nds.write(got["w"] + PICKS, struct.pack("<2H", 1, 2))

    hooks = {sc.handler(nds, 73): on73, at[fc.CASE]: on103, fs.NEW_SET: new_set, at[TAKE]: on99,
             at[NEXT_FOE]: on100, at[SWAP]: on101}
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
    after = {"party sets": list(struct.unpack("<3H", nds.read(w + PARTY_SETS, 6))), "trades": nds.u16(w + 8)}
    trainer = struct.unpack("<H", nds.read(w + fs.TRAINERS + 2, 2))[0]
    rentals, foes = got["set"]["rentals"], got["set"]["foes"]

    def kept(s):
        m = data.sets[s]
        return struct.unpack_from("<H", m, 0)[0], struct.unpack_from("<H", m, 0xC)[0]

    taken = [kept(rentals[k]) for k in (5, 0, 2)] + [kept(s) for s in foes]
    _, lo, hi = next(r for r in ROWS if r[0] > trainer)
    draw = fs.Draws(NEXT)
    want = []
    while len(want) < 3:
        s = hi - draw() % (hi - lo + 1)
        species, item = kept(s)
        if not any(species == a or item == b for a, b in taken + [kept(q) for q in want]):
            want.append(s)
    failed = 0

    def check(name, value, predicted):
        nonlocal failed
        ok = value == predicted
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {value}" + ("" if ok else f" (predicted {predicted})"), flush=True)

    before = got["before"]
    check("99: the party's sets", before["party sets"], [rentals[5], rentals[0], rentals[2]])
    check("100: the offer", before["offer"], foes)
    check(f"100: the next foe for trainer {trainer}", before["foes"], want)
    check("101: the party's sets, the trades", (after["party sets"], after["trades"]),
          ([rentals[5], foes[2], rentals[2]], 1))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
