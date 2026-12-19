"""The Battle Factory's new set, frontier command 93 0 (frontier-factory.md, A new set), from the house state of
script_commands.py: the test-bed script runs 504 and 708 3 (the Factory's scene) with 0x40B8, 0x40B9 and 0x4003 at 0
(Level 50, singles, no streak). As 93's new-set routine (0x02233BAC) starts, its first argument is the work block W
and the field LCG is pinned. The block is then compared with a prediction from the explainer's reading
(factory-battle-setup.txt part 2) and the ROM's set file (pl_btdpm), every draw `rand` the LCG's high half:
- 14 trainers at W + 0x18, each lo + rand % (hi - lo) from (0, 99), or (100, 119) at positions 6 and 13, a repeat
  drawn again;
- six rentals at W + 0x254, each 150 - rand % 150 (sets 1-150), drawn again when its species or item is an earlier
  one's; their IVs at W + 0x260 are 0;
- their records at W + 0x280, 0x38 bytes each: for each, an OT (two draws) and a personality (two draws, again until
  its nature is the set's and it is not shiny); the personality is checked;
- then slot 4 and then slot 5 swap places with slot rand % 6;
- three foe sets at W + 0x3D2, drawn as the rentals and also again on a rental's species or item.
About 1 min. usage: run.sh frontier_factory_set.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import frontier_tower_team as ft  # noqa: E402
import script_commands as sc  # noqa: E402
from ndsfs import Rom  # noqa: E402
from nds import LCG_ADD, LCG_MUL, MASK32, ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

NEW_SET, SCENE, FACTORY = 0x02233BAC, 708, 3
TRAINERS, RENTALS, RENTAL_IVS, RECORDS, RECORD, FOES = 0x18, 0x254, 0x260, 0x280, 0x38, 0x3D2
NORMAL, LAST, LAST_AT = (0, 99), (100, 119), (6, 13)
SETS = 150
SEEDS = [0x12345678, 0x0BADF00D, 0x77777777]


class Draws:
    def __init__(self, x: int):
        self.x = x

    def __call__(self) -> int:
        self.x = (self.x * LCG_MUL + LCG_ADD) & MASK32
        return self.x >> 16


def predicted(data: ft.Data, seed: int) -> dict:
    draw = Draws(seed)

    def kept(s: int) -> tuple:
        m = data.sets[s]
        return struct.unpack_from("<H", m, 0)[0], struct.unpack_from("<H", m, 0xC)[0]

    def picks(count: int, taken: list) -> list:
        out = []
        while len(out) < count:
            s = SETS - draw() % SETS
            species, item = kept(s)
            if any(species == a or item == b for a, b in taken + [kept(q) for q in out]):
                continue
            out.append(s)
        return out

    trainers = []
    for p in range(14):
        lo, hi = LAST if p in LAST_AT else NORMAL
        while (t := lo + draw() % (hi - lo)) in trainers:
            pass
        trainers.append(t)
    rentals = picks(6, [])
    pids = []
    for s in rentals:
        m = data.sets[s]
        ot = draw() | draw() << 16
        while True:
            pid = draw() | draw() << 16
            if pid % 25 == m[0xB] and not ft.shiny(ot, pid):
                break
        pids.append(pid)
    for slot in (4, 5):
        r = draw() % 6
        rentals[slot], rentals[r] = rentals[r], rentals[slot]
        pids[slot], pids[r] = pids[r], pids[slot]
    foes = picks(3, [kept(s) for s in rentals])
    return {"trainers": trainers, "rentals": rentals, "ivs": [0] * 6, "pids": pids, "foes": foes}


def ran(nds: Nds, seed: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {}

    def on73(addr, size):
        if "on" in got:
            return
        got["on"] = True
        for v in (0x40B8, 0x40B9, 0x4003):
            nds.w16(sc.variable(v), 0)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(504, SCENE) + bytes([FACTORY]) + words(2))

    def new_set(addr, size):
        if "w" not in got:
            got["w"] = nds.register("r0")
            nds.pin_rng(seed)

    hooks = {sc.handler(nds, 73): on73, NEW_SET: new_set}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(200):
        if f == 4:
            nds.hold()
        nds.run(1)
        if "w" in got and f > 60:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    w = got["w"]
    return {"trainers": list(struct.unpack("<14H", nds.read(w + TRAINERS, 28))),
            "rentals": list(struct.unpack("<6H", nds.read(w + RENTALS, 12))),
            "ivs": list(nds.read(w + RENTAL_IVS, 6)),
            "pids": [nds.u32(w + RECORDS + RECORD * k + 0x10) for k in range(6)],
            "foes": list(struct.unpack("<3H", nds.read(w + FOES, 6)))}


def main() -> int:
    data = ft.Data(Rom(Path(sys.argv[1]).read_bytes()))
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for seed in SEEDS:
        want, got = predicted(data, seed), ran(nds, seed)
        for part in want:
            ok = want[part] == got[part]
            failed += not ok
            miss = "" if ok else f" (predicted {want[part]})"
            print(f"{'ok  ' if ok else 'FAIL'} seed {seed:#x}: {part} {got[part]}{miss}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
