"""A new Battle Arcade set (frontier-arcade.md, A new set), from the house state of script_commands.py: the test-bed
script gives the party three Pokémon with 150 (as frontier_castle_award.py), then runs 504 and 708 15 (the Arcade's
scene) with 0x4003 (resume) 0, 0x40BE the mode and the party slots 0, 1, 2 in 0x4002, 0x4005 and 0x4006. Before
it the save's "streak goes on" bits (section 23 + 0x1624) and the mode's streak record (0x5F + 2 × mode) are set for
the case. The field generator is pinned as 185 starts its trainers
(0x0223BD28). After the scene's first commands the work block W (its address at 0x02241ACC) is read and checked
against the rules of frontier-arcade.md, A new set, as frontier/arcade.cpp plays them:
- the mode W + 0x10, the battle W + 0x11 (0), the random flag W + 0x12 (0) and the panel W + 0x13 (32, none);
- the streak W + 0x18 (the record when the mode's bit is set, else 0), the sets cleared W + 0x1A (streak / 7) and
  the board's speed W + 0x1C (5 from 7 sets, 4 from 4, else 3);
- the 14 trainers W + 0x78: one draw each in the round's ranges, drawn again when equal to an earlier one; Dahlia
  (311, 312) for battles 21 and 49 in the single mode, with no draw;
- the copies, party W + 0x70: levels 50, 50 and 40 (one above 50 brought down), no held items; and the real
  party's held items of the slots noted at W + 0x412;
- the first foe's three at W + 0x330 (0x38 bytes each): species, IVs 3 for a trainer below 100, and personalities,
  drawn as the Castle's (frontier_castle_set.py).
About 3 min. usage: run.sh frontier_arcade_set.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import day_care_egg as de  # noqa: E402
import frontier_castle_award as ca  # noqa: E402
import frontier_factory_set as fs  # noqa: E402
import frontier_tower_team as ft  # noqa: E402
import script_commands as sc  # noqa: E402
import script_tower_work as tw  # noqa: E402
from ndsfs import Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SCENE, ARCADE, END = 708, 15, 1
WORK = 0x02241ACC
PICKS = 0x0223BD28
TRAINERS, RECORDS, RECORD_BYTES = 0x78, 0x330, 0x38
BITS, STREAK = 0x1624, 0x5F
TEAM = 3
PARTY, HELD = 0x70, 0x412
# The rounds' ranges [lo, hi), the seventh battle's from its own row (frontier/facility.cpp).
NORMAL = [(0, 99), (80, 119), (100, 139), (120, 159), (140, 179), (160, 199), (180, 219), (200, 299)]
LAST = [(100, 119), (120, 139), (140, 159), (160, 179), (180, 199), (200, 219), (220, 239), (200, 299)]
DAHLIA = {21: 311, 49: 312}
# (mode, seed, the mode's bit set, the streak record)
CASES = [(0, 0x12345678, False, 0), (1, 0x12345678, False, 0), (0, 0x0BADF00D, False, 0),
         (0, 0x77777777, True, 14), (1, 0x77777777, True, 14), (0, 0x0BADF00D, True, 30), (1, 0x12345678, True, 52)]


def predicted(data: ft.Data, mode: int, seed: int, streak: int) -> dict:
    draw = fs.Draws(seed)
    sets_cleared = streak // 7
    r = min(sets_cleared, 7)
    trainers = []
    for p in range(14):
        number = 7 * r + p + 1
        if mode == 0 and number in DAHLIA:
            trainers.append(DAHLIA[number])
            continue
        lo, hi = LAST[r] if p in (6, 13) else NORMAL[r]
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
    copies = {"levels": [min(lv, 50) for _, lv, _ in ca.GIVEN], "items": [0] * TEAM,
              "held": [item for _, _, item in ca.GIVEN]}
    speed = 5 if sets_cleared >= 7 else 4 if sets_cleared >= 4 else 3
    return {"head": {"mode": mode, "battle": 0, "random": 0, "panel": 32, "streak": streak,
                     "sets_cleared": sets_cleared, "speed": speed},
            "copies": copies, "trainers": trainers,
            "species": [struct.unpack_from("<H", data.sets[s], 0)[0] & 0x7FF for s in picked],
            "ivs": [ft.iv(trainers[0])] * TEAM, "pids": pids}


def ran(nds: Nds, mode: int, seed: int, goes_on: bool, streak: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {"on": False, "pinned": False}

    def on73(addr, size):
        if got["on"]:
            return
        got["on"] = True
        for v, x in ((0x4003, 0), (0x40BE, mode), (0x4002, 0), (0x4005, 1), (0x4006, 2)):
            nds.w16(sc.variable(v), x)
        s23 = tw.section(nds, 23)
        nds.write(s23 + BITS, bytes([(1 << mode) if goes_on else 0]))
        nds.w16(s23 + 2 * (STREAK + 2 * mode), streak)
        given = b"".join(words(ca.GIVE, sp, lv, item, 0x8000) for sp, lv, item in ca.GIVEN)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, given + words(504, SCENE) + bytes([ARCADE]) + words(END))

    def picks(addr, size):
        if not got["pinned"]:
            got["pinned"] = True
            nds.pin_rng(seed)

    hooks = {sc.handler(nds, 73): on73, PICKS: picks}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(600):
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    w = nds.u32(WORK)
    if not got["pinned"] or not 0x02000000 <= w < 0x02400000:
        raise RuntimeError(f"185 did not draw: {got}, W {w:#x}")
    h = nds.read(w + 0x10, 0x10)
    party = [nds.u32(w + PARTY) + ca.ENTRY_FIRST + ca.ENTRY_SIZE * k for k in range(TEAM)]
    copies = {"levels": [ca.battle_values(nds, at)[2] & 0xFF for at in party],
              "items": [struct.unpack_from("<H", de.sections(nds.read(at, 0x88))["A"], 2)[0] for at in party],
              "held": list(struct.unpack("<3H", nds.read(w + HELD, 6)))}
    records = [nds.read(w + RECORDS + RECORD_BYTES * k, RECORD_BYTES) for k in range(TEAM)]
    return {"head": {"mode": h[0], "battle": h[1], "random": h[2], "panel": h[3],
                     "streak": struct.unpack_from("<H", h, 8)[0], "sets_cleared": struct.unpack_from("<H", h, 0xA)[0],
                     "speed": h[0xC]},
            "copies": copies, "trainers": list(struct.unpack("<14H", nds.read(w + TRAINERS, 28))),
            "species": [struct.unpack_from("<H", r, 0)[0] for r in records],
            "ivs": [struct.unpack_from("<I", r, 0x14)[0] & 0x1F for r in records],
            "pids": [struct.unpack_from("<I", r, 0x10)[0] for r in records]}


def main() -> int:
    data = ft.Data(Rom(Path(sys.argv[1]).read_bytes()))
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for mode, seed, goes_on, streak in CASES:
        got = ran(nds, mode, seed, goes_on, streak)
        want = predicted(data, mode, seed, streak if goes_on else 0)
        for name in ("head", "copies", "trainers", "species", "ivs", "pids"):
            ok = got[name] == want[name]
            failed += not ok
            print(f"{'ok  ' if ok else 'FAIL'} mode {mode} seed {seed:#x} streak {streak} bit {int(goes_on)} {name}: "
                  f"{got[name]}" + ("" if ok else f" (predicted {want[name]})"), flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
