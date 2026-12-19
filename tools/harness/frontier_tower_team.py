"""The Battle Tower's foe team (frontier-scripts.md, The Battle Tower's 132, case 0x28), from the house state of
script_commands.py: as 73 starts, the points record's day seed (section 23 + 0x954 + 4) is set and the test-bed
script is replaced by `475 0 M`, `477 57`, `477 52` (the generator and the set's trainers, script_tower_set.py),
504 and 708 5. As the scene's first 132 starts, it is overwritten with `132 0x28 0 v` and 1. The work block's foe
entry (W + 0x78) and generator are then compared with a prediction from the ROM's set files (frontier-sets.md) and
the explainer's reading (tower-battle-setup.txt part 2): the sets picked by draws (a repeated species draws again; a
repeated item too, until 50 such), the IVs by trainer, two draws for the OT id, two a try for each personality until
its nature is the set's and it is not shiny, the effort values, the ability and the friendship.
About 1 min. usage: run.sh frontier_tower_team.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import frontier_flow as ff  # noqa: E402
import script_commands as sc  # noqa: E402
import script_tower_set as ts  # noqa: E402
import script_tower_work as tw  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

TOWER_SCENE, CASE, FOE_TEAM, LOOK, COPY, END = 5, 132, 0x28, 0x29, 61, 1
OUT = 0x4050
LOOKS_ARM9, LOOKS_OV104, LOOK_PAIRS, NO_LOOK = 0x020EBD98, 0x0223F298, 63, 3
ENTRY, ENTRY_BYTES, MONS, MON_BYTES = 0x78, 0x110, 0x30, 0x38
IV_STEPS = [(100, 3), (120, 6), (140, 9), (160, 12), (180, 15), (200, 18), (220, 21)]
REPLACED = [213, 157, 234, 217]
ITEM_TRIES = 50


class Data:
    def __init__(self, rom: Rom):
        ids = {p: i for i, p in rom.names.items()}
        tr = Narc(rom.file(ids["battle/b_pl_tower/pl_btdtr.narc"]))
        pm = Narc(rom.file(ids["battle/b_pl_tower/pl_btdpm.narc"]))
        personal = Narc(rom.file(ids["poketool/personal/pl_personal.narc"]))
        self.trainers = []
        for i in range(tr.count):
            m = tr.member(i)
            c, n = struct.unpack_from("<HH", m, 0)
            self.trainers.append((c, list(struct.unpack_from(f"<{n}H", m, 4))))
        self.sets = [pm.member(i) for i in range(pm.count)]
        self.abilities = [(personal.member(i)[0x16], personal.member(i)[0x17]) for i in range(personal.count)]


def iv(trainer: int) -> int:
    return next((v for limit, v in IV_STEPS if trainer < limit), 31)


def shiny(ot: int, pid: int) -> bool:
    return (ot >> 16 ^ ot & 0xFFFF ^ pid >> 16 ^ pid & 0xFFFF) < 8


def predicted(data: Data, trainer: int, count: int, x: int) -> tuple[list, int, int]:
    def draw() -> int:
        nonlocal x
        x = ts.step(x)
        return (x // 0xFFFF) & 0xFFFF

    _, sets = data.trainers[trainer]
    picked, species, items, tries = [], [], [], 0
    while len(picked) < count:
        s = sets[draw() % len(sets)]
        m = data.sets[s]
        sp, item = struct.unpack_from("<H", m, 0)[0], struct.unpack_from("<H", m, 0xC)[0]
        if sp in species:
            continue
        if tries < ITEM_TRIES and item != 0 and item in items:
            tries += 1
            continue
        picked.append(s)
        species.append(sp)
        items.append(item)
    replaced = tries >= ITEM_TRIES
    lo = draw()
    ot = lo | draw() << 16
    out = []
    for slot, s in enumerate(picked):
        m = data.sets[s]
        while True:
            lo = draw()
            pid = lo | draw() << 16
            if pid % 25 == m[0xB] and not shiny(ot, pid):
                break
        flagged = [k for k in range(6) if m[0xA] >> k & 1]
        ev = min(510 // len(flagged), 255) if flagged else 0
        sp = struct.unpack_from("<H", m, 0)[0]
        a1, a2 = data.abilities[sp]
        moves = list(struct.unpack_from("<4H", m, 2))
        out.append({"set": s, "species": sp, "item": REPLACED[slot] if replaced else struct.unpack_from("<H", m, 0xC)[0],
                    "moves": moves, "ot": ot, "pid": pid, "iv": iv(trainer),
                    "evs": [ev if k in flagged else 0 for k in range(6)],
                    "ability": a2 if a2 and pid & 1 else a1, "friendship": 0 if 218 in moves else 255})
    return out, x, replaced


def ran(nds: Nds, by: dict, mode: int, seed: int) -> dict:
    got = {"fs": None, "done": False}

    def on73(addr, size):
        if got["fs"] is not None:
            return
        got["fs"] = nds.u32(nds.register("r0") + tw.FIELD_SYSTEM)
        rec = tw.section(nds, 23) + ts.POINTS
        nds.write(rec + 4, seed.to_bytes(4, "little"))
        nds.write(rec + 8, (nds.u16(rec + 8) & ~(1 << (8 + mode))).to_bytes(2, "little"))
        pre = words(tw.MAKE, 0, mode, tw.TOWER, ts.SEED, 0, 0x8004, tw.TOWER, ts.TRAINERS, 0, 0x8004)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, pre + words(ff.CLOSE_MAP, ff.FRONTIER) + bytes([TOWER_SCENE]) +
                  words(ff.END))

    def on132(addr, size):
        if got["done"]:
            return
        got["done"] = True
        w = nds.u32(got["fs"] + tw.WORK)
        got["before"] = {"random": nds.u32(w + 8), "battle": nds.u8(w + 0xC), "size": nds.u8(w + 0xE),
                         "trainers": [nds.u16(w + 0x3E + 2 * i) for i in range(7)]}
        ctx = nds.register("r0")
        pc = next(a for a in (nds.u32(ctx + 4 * k) for k in range(16))
                  if 0x02000000 <= a < 0x02400000 and nds.u16(a - 2) == CASE)
        nds.write(pc - 2, words(CASE, FOE_TEAM, 0, 0x8000, CASE, LOOK, 0, 0x8001, COPY, OUT, 0x8001,
                                CASE, LOOK, 1, 0x8002, COPY, OUT + 1, 0x8002, END))

    at132 = next(a for a, k in by.items() if k == CASE)
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    nds.hook("exec", sc.handler(nds, 73), on73)
    nds.hook("exec", at132, on132)
    nds.hold("a")
    for f in range(120):
        if f == 4:
            nds.hold()
        nds.run(1)
    nds.hook("exec", sc.handler(nds, 73), None)
    nds.hook("exec", at132, None)
    w = nds.u32(got["fs"] + tw.WORK)
    e = w + ENTRY
    mons = []
    for k in range(got["before"]["size"]):
        a = e + MONS + MON_BYTES * k
        mons.append({"species": nds.u16(a), "item": nds.u16(a + 2), "moves": [nds.u16(a + 4 + 2 * i) for i in range(4)],
                     "ot": nds.u32(a + 0xC), "pid": nds.u32(a + 0x10), "ivword": nds.u32(a + 0x14),
                     "evs": list(nds.read(a + 0x18, 6)), "ability": nds.u8(a + 0x20), "friendship": nds.u8(a + 0x21),
                     "raw": nds.read(a, MON_BYTES).hex()})
    looks = [nds.read(LOOKS_ARM9, 4 * LOOK_PAIRS), nds.read(LOOKS_OV104, 4 * LOOK_PAIRS)]
    return {"looks": looks, "got_looks": [nds.u16(sc.variable(OUT)), nds.u16(sc.variable(OUT + 1))],
            "class1": nds.u8(e + ENTRY_BYTES + 4), "before": got["before"], "trainer": nds.u16(e), "class": nds.u8(e + 4), "random": nds.u32(w + 8),
            "mons": mons, "raw": nds.read(e, 0x30).hex()}


def main() -> int:
    rom_bytes = Path(sys.argv[1]).read_bytes()
    data = Data(Rom(rom_bytes))
    by = ff.handlers(rom_bytes)
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, got, want):
        nonlocal failed
        ok = got == want
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}" + ("" if ok else f" (predicted {want})"), flush=True)

    for mode, seed in ((0, 0x12345678), (0, 0x0BADF00D), (1, 0x01020304)):
        got = ran(nds, by, mode, seed)
        b = got["before"]
        trainer = b["trainers"][b["battle"] - 1]
        want, after, replaced = predicted(data, trainer, b["size"], b["random"])
        print(f"mode {mode} S {seed:#x}: before {b}, entry {got['raw']}, replaced {replaced}")
        for m in got["mons"]:
            print("  mon", m["raw"])
        name = f"mode {mode}, S {seed:#x}"
        check(f"{name}: the trainer and class", (got["trainer"], got["class"]), (trainer, data.trainers[trainer][0]))
        check(f"{name}: the generator after", got["random"], after)
        pairs = {struct.unpack_from("<H", got["looks"][1], 4 * i)[0]: struct.unpack_from("<H", got["looks"][1], 4 * i + 2)[0]
                 for i in range(LOOK_PAIRS)}
        check(f"{name}: the two copies of the class-look table", got["looks"][0] == got["looks"][1], True)
        check(f"{name}: 0x29 0 and 1, the foes' looks", got["got_looks"],
              [pairs.get(got["class"], NO_LOOK), pairs.get(got["class1"], NO_LOOK)])
        print("class table", sorted(pairs.items())[:5], "class1", got["class1"])
        for k, (g, w) in enumerate(zip(got["mons"], want)):
            check(f"{name} #{k}: species, item, moves", (g["species"], g["item"], g["moves"]),
                  (w["species"], w["item"], w["moves"]))
            check(f"{name} #{k}: OT id, personality", (g["ot"], g["pid"]), (w["ot"], w["pid"]))
            check(f"{name} #{k}: IVs, EVs, ability, friendship",
                  (g["ivword"] & 0x3FFFFFFF, g["evs"], g["ability"], g["friendship"]),
                  (sum(w["iv"] << 5 * i for i in range(6)), w["evs"], w["ability"], w["friendship"]))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
