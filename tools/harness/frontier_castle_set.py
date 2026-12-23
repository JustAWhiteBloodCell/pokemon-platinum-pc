"""A new Battle Castle set (frontier-castle.md, A new set), from the house state of script_commands.py: the test-bed
script runs 504 and 708 11 (the Castle's scene) with 0x4003 (resume) 0, 0x40BD the mode and the party slots 0, 1, 2
in 0x4002, 0x4005 and 0x4006. The field generator is pinned as 152 starts its trainers (0x022365A0). After the
scene's first commands the work block W (its address at 0x02241AC8) is read and checked against the explainer's
reading (castle-cmds.txt, castle-battle-setup.txt):
- the mode W + 0x10, battle W + 0x11, streak W + 0x14 and sets W + 0x16 are 0, the slots W + 0x24 are 0, 1, 2;
- the 14 trainers W + 0x30: one draw each in the Factory's ranges (set 0: 0-99, the seventh 100-119), drawn again
  when equal to an earlier one;
- the first foe's three, of trainer W + 0x30[0]: set ids W + 0x26C drawn from its list, none sharing a species or
  an item; IVs W + 0x274 3 for a trainer below 100; personalities W + 0x278 each after two draws of a trainer id,
  then two draws a try until the nature is the set's and it is not shiny, as the Factory's rentals.
About 1 min. usage: run.sh frontier_castle_set.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import frontier_factory_set as fs  # noqa: E402
import frontier_tower_team as ft  # noqa: E402
import script_commands as sc  # noqa: E402
from ndsfs import Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SCENE, CASTLE, END = 708, 11, 1
WORK = 0x02241AC8
PICKS = 0x022365A0
TRAINERS, SET_IDS, IVS, PIDS = 0x30, 0x26C, 0x274, 0x278
SEEDS = [0x12345678, 0x0BADF00D, 0x77777777]
TEAM = 3


def predicted(data: ft.Data, seed: int) -> dict:
    draw = fs.Draws(seed)
    trainers = []
    for p in range(14):
        lo, hi = fs.LAST if p in fs.LAST_AT else fs.NORMAL
        while (t := lo + draw() % (hi - lo)) in trainers:
            pass
        trainers.append(t)
    sets = data.trainers[trainers[0]][1]
    picked, species, items = [], [], []
    while len(picked) < TEAM:
        s = sets[draw() % len(sets)]
        m = data.sets[s]
        sp, item = struct.unpack_from("<H", m, 0)[0] & 0x7FF, struct.unpack_from("<H", m, 0xC)[0]
        if sp in species or item in items:
            continue
        picked.append(s)
        species.append(sp)
        items.append(item)
    pids = []
    for s in picked:
        ot = draw() | draw() << 16
        while True:
            pid = draw() | draw() << 16
            if pid % 25 == data.sets[s][0xB] and not ft.shiny(ot, pid):
                break
        pids.append(pid)
    return {"trainers": trainers, "sets": picked, "ivs": [ft.iv(trainers[0])] * TEAM, "pids": pids}


def ran(nds: Nds, mode: int, seed: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {"on": False, "pinned": False}

    def on73(addr, size):
        if got["on"]:
            return
        got["on"] = True
        for v, x in ((0x4003, 0), (0x40BD, mode), (0x4002, 0), (0x4005, 1), (0x4006, 2)):
            nds.w16(sc.variable(v), x)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, words(504, SCENE) + bytes([CASTLE]) + words(END))

    def picks(addr, size):
        if not got["pinned"]:
            got["pinned"] = True
            nds.pin_rng(seed)

    hooks = {sc.handler(nds, 73): on73, PICKS: picks}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(200):
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    w = nds.u32(WORK)
    if not got["pinned"] or not 0x02000000 <= w < 0x02400000:
        raise RuntimeError(f"152 did not draw: {got}, W {w:#x}")
    head = nds.read(w + 0x10, 0x18)
    return {"mode": head[0], "battle": head[1], "streak": struct.unpack_from("<H", head, 4)[0],
            "sets_cleared": struct.unpack_from("<H", head, 6)[0], "cp_before": struct.unpack_from("<H", head, 0x10)[0],
            "slots": list(head[0x14:0x17]),
            "trainers": list(struct.unpack("<14H", nds.read(w + TRAINERS, 28))),
            "sets": list(struct.unpack(f"<{TEAM}H", nds.read(w + SET_IDS, 2 * TEAM))),
            "ivs": list(nds.read(w + IVS, TEAM)),
            "pids": list(struct.unpack(f"<{TEAM}I", nds.read(w + PIDS, 4 * TEAM)))}


def main() -> int:
    data = ft.Data(Rom(Path(sys.argv[1]).read_bytes()))
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for mode in (0, 1):
        for seed in SEEDS:
            got = ran(nds, mode, seed)
            want = predicted(data, seed)
            head = {k: got[k] for k in ("mode", "battle", "streak", "sets_cleared", "slots")}
            checks = [("head", head, {"mode": mode, "battle": 0, "streak": 0, "sets_cleared": 0, "slots": [0, 1, 2]})]
            checks += [(k, got[k], want[k]) for k in ("trainers", "sets", "ivs", "pids")]
            for name, g, w in checks:
                ok = g == w
                failed += not ok
                print(f"{'ok  ' if ok else 'FAIL'} mode {mode} seed {seed:#x} {name}: {g}"
                      + ("" if ok else f" (predicted {w})"), flush=True)
            print(f"     CP before the 10: {got['cp_before']}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
