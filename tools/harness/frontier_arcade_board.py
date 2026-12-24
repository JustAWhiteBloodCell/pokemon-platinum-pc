"""The Battle Arcade's board and panels (frontier-arcade.md, The board; The panels), from a new single-mode set made as
frontier_arcade_set.py makes it. The scene's script is written over from its first 189: 195, then 197 for each panel.
As 195 starts, W gets a score, a streak, a set count, a speed and the random flag, and the field generator is pinned.
Nobody touches the board, so it stops when its 900 frames (two emulated ones each) are over. Checked against the
rules of frontier/arcade_board.cpp, with the tables read from the ROM:
- the landed panel W + 0x13, the first draw W + 0x20, and the generator 34 draws on, and a draw more for each cursor
  step with the random flag; the flag W + 0x12 clear after;
- a touch in the middle stops the board early, 34 draws on;
- as each 197 starts, W + 0x13 is a panel, W + 0x20 a chosen draw and both parties are well with 5 HP lost; after it,
  every member's HP, status, held item and level, W + 0x14 (condition), W + 0x12, W + 0x1C (speed), W + 0x1F and the
  draws made.
About 5 min. usage: run.sh frontier_arcade_board.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import day_care_egg as de  # noqa: E402
import frontier_arcade_set as fa  # noqa: E402
import frontier_castle_award as ca  # noqa: E402
import frontier_factory_set as fs  # noqa: E402
import frontier_flow as ff  # noqa: E402
import script_commands as sc  # noqa: E402
import script_tower_work as tw  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import RNG_LCG, ROOT, Nds, lcg_draws  # noqa: E402
from script_commands import words  # noqa: E402

FOES_READY, BOARD, APPLY, END = 189, 195, 197, 1
CONDITION, RANDOM, PANEL, STREAK, SETS, SPEED, SCORE, NO_EFFECT, DRAW = (0x14, 0x12, 0x13, 0x18, 0x1A, 0x1C, 0x1D, 0x1F,
                                                                         0x20)
FOE_PARTY = 0x74
LOST, OPENING_DRAWS, TIMER, CELLS = 5, 34, 900, 16
CLASS_FROM = [0, 9, 18, 27, 32]
TIMED = [27, 24, 25, 26, 28, 29, 31]
CONDITIONS = {18: 0x3E9, 19: 2, 20: 0xA, 21: 5, 22: 0xE, 23: 0x3EA}
# (seed, score, streak, sets cleared, speed, random, the frame of a touch or None)
BOARDS = [(0x12345678, 0, 0, 0, 3, 0, None), (0x0BADF00D, 24, 9, 1, 5, 0, None), (0x77777777, 17, 18, 2, 0, 0, None),
          (0x31415926, 12, 27, 3, 7, 0, None), (0x27182818, 7, 30, 4, 6, 1, None), (0x0F1E2D3C, 21, 6, 0, 4, 1, None),
          (0x55AA55AA, 5, 45, 6, 1, 1, None), (0x00C0FFEE, 16, 34, 4, 2, 0, None), (0x12345678, 10, 0, 0, 3, 0, 300)]


class Tables:
    def __init__(self, rom: Rom) -> None:
        o108, o104 = (rom.file(rom.overlays[k].file_id) for k in (108, 104))
        self.sets, self.battles = o108[0x1C38:0x1C38 + 32], o108[0x1BA0:0x1BA0 + 7]
        self.weights = [o108[0x1BD0 + 4 * r:0x1BD4 + 4 * r] for r in range(5)]
        self.scores, self.steps = o108[0x1B9C:0x1BA0], o108[0x1BAF:0x1BAF + 16:2]
        lists = [(0x11E28, 8), (0x11EB2, 20), (0x11E58, 10), (0x11E6C, 11), (0x11E98, 13), (0x11E82, 11)]
        read = [list(struct.unpack_from(f"<{n}H", o104, at)) for at, n in lists]
        self.berries, self.items = read[:3], read[3:]
        ids = {p: i for i, p in rom.names.items()}
        self.personal = Narc(rom.file(ids["poketool/personal/pl_personal.narc"]))

    def pool(self, streak: int, sets: int) -> list:
        battle = 6 if streak == 9999 else streak % 7
        good = [p for p in range(32) if self.sets[p] >> min(sets, 6) & 1
                and (p not in TIMED or self.battles[TIMED.index(p)] >> battle & 1)]
        return [[p for p in good if lo <= p < hi] for lo, hi in zip(CLASS_FROM, CLASS_FROM[1:])]

    def board(self, seed: int, score: int, streak: int, sets: int) -> tuple:
        draw, pool = fs.Draws(seed), self.pool(streak, sets)
        row = next((r for r, s in enumerate(self.scores) if score >= s), 4)
        first, cursor, cells = draw(), draw() % CELLS, []
        for _ in range(CELLS):
            percent, pick, c, total = draw() % 100, draw(), 0, self.weights[row][0]
            while percent >= total and c < 3:
                c += 1
                total += self.weights[row][c]
            at = pick % len(pool[c]) if pool[c] else 0
            while not pool[c]:
                c += 1
            cells.append(pool[c][at])
        return first, cursor, cells, draw


def member(nds: Nds, party: int, k: int) -> int:
    return party + ca.ENTRY_FIRST + ca.ENTRY_SIZE * k


def state(nds: Nds, w: int) -> dict:
    out = {"lcg": nds.u32(RNG_LCG), "condition": nds.u16(w + CONDITION), "random": nds.u8(w + RANDOM),
           "speed": nds.u8(w + SPEED), "no effect": nds.u8(w + NO_EFFECT)}
    for side, at in (("player", fa.PARTY), ("foe", FOE_PARTY)):
        out[side] = []
        for k in range(fa.TEAM):
            m = member(nds, nds.u32(w + at), k)
            v = ca.battle_values(nds, m)
            a = de.sections(nds.read(m, 0x88))["A"]
            out[side].append({"hp": v[ca.HP], "max": v[ca.MAX_HP], "status": v[ca.STATUS] | v[ca.STATUS + 1] << 16,
                              "level": v[2] & 0xFF, "item": struct.unpack_from("<H", a, 2)[0],
                              "species": struct.unpack_from("<H", a, 0)[0], "ability": a[0xD]})
    return out


def applied(t: Tables, s: dict, panel: int, first: int, sets: int, seed: int) -> dict:
    """197's rules on the state `s`, but for a raised member's HP."""
    out = {**s, "player": [dict(m) for m in s["player"]], "foe": [dict(m) for m in s["foe"]]}
    draw = fs.Draws(seed)
    if panel in CONDITIONS:
        out["condition"] = CONDITIONS[panel]
    elif panel in (24, 25):
        out["speed"] = min(s["speed"] + 1, 7) if panel == 24 else max(s["speed"] - 1, 0)
    elif panel == 26:
        out["random"] = 1
    if panel >= 18:
        out["lcg"] = seed
        return out
    team, kind = out["foe" if panel < 9 else "player"], panel % 9
    types = {k: t.personal.member(m["species"])[6:8] for k, m in enumerate(team)}
    immune = {1: ((3, 8), (17,)), 2: ((4,), (7,)), 3: ((10,), (41,)), 4: ((), (15, 72)), 5: ((15,), (40,))}
    if kind in immune:
        no_types, no_abilities = immune[kind]
        well = [k for k in range(fa.TEAM) if set(types[k]) & set(no_types) or team[k]["ability"] in no_abilities]
        order = range(fa.TEAM) if kind < 4 else [(first + k) % fa.TEAM for k in range(fa.TEAM)]
        hit = [k for k in order if k not in well][:fa.TEAM if kind < 4 else 1]
        for k in hit:
            team[k]["status"] = {1: 8, 2: 0x40, 3: 0x10, 5: 0x20}.get(kind) or (draw() & 3) + 2
        out["no effect"] = int(not hit)
    for m in team:
        if kind == 0:
            m["hp"] = m["max"] - (m["max"] * 12 // 10 - m["max"])
        elif kind in (6, 7):
            options = (t.berries if kind == 6 else t.items)[min(sets // 3, 2)]
            m["item"] = options[first % len(options)]
        elif kind == 8:
            m["level"] += 3
    out["lcg"] = draw.x
    return out


def ran(nds: Nds, at: dict, case: tuple, panels: list) -> tuple:
    seed, score, streak, sets, speed, random, touch = case
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got, steps = {}, []

    def on73(_addr, _size):
        if "on" in got:
            return
        got["on"] = True
        for v, x in ((0x4003, 0), (0x40BE, 0), (0x4002, 0), (0x4005, 1), (0x4006, 2)):
            nds.w16(sc.variable(v), x)
        nds.write(tw.section(nds, 23) + fa.BITS, bytes([0]))
        given = b"".join(words(ca.GIVE, sp, lv, item, 0x8000) for sp, lv, item in ca.GIVEN)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, given + words(504, fa.SCENE) + bytes([fa.ARCADE]) + words(1))

    def on189(_addr, _size):
        if "w" in got:
            return
        got["w"] = nds.u32(fa.WORK)
        ctx = nds.register("r0")
        pc = next(a for a in (nds.u32(ctx + 4 * k) for k in range(16))
                  if 0x02000000 <= a < 0x02400000 and nds.u16(a - 2) == FOES_READY)
        nds.write(pc, words(BOARD, *[APPLY] * (len(panels) + 1), END))

    def on195(_addr, _size):
        w = got["w"]
        nds.w16(w + STREAK, streak)
        nds.w16(w + SETS, sets)
        for offset, value in ((SCORE, score), (SPEED, speed), (RANDOM, random)):
            nds.write(w + offset, bytes([value]))
        nds.pin_rng(seed)
        got["board"] = True

    def on197(_addr, _size):
        if "done" in got:
            return
        w = got["w"]
        if "landed" not in got:
            got["landed"] = {"panel": nds.u8(w + PANEL), "first": nds.u16(w + DRAW), "random": nds.u8(w + RANDOM),
                             "lcg": nds.u32(RNG_LCG)}
        else:
            steps[-1].append(state(nds, w))
        if len(steps) == len(panels):
            got["done"] = True
            return
        panel, first = panels[len(steps)]
        nds.write(w + PANEL, bytes([panel]))
        nds.w16(w + DRAW, first)
        nds.w16(w + CONDITION, 0)
        for offset, value in ((RANDOM, 0), (NO_EFFECT, 0)):
            nds.write(w + offset, bytes([value]))
        for party in (fa.PARTY, FOE_PARTY):
            for k in range(fa.TEAM):
                m = member(nds, nds.u32(w + party), k)
                ca.set_values(nds, m, ca.battle_values(nds, m)[ca.MAX_HP] - LOST, 0)
        nds.pin_rng(seed)
        steps.append([state(nds, w)])

    hooks = {sc.handler(nds, 73): on73, at[FOES_READY]: on189, at[BOARD]: on195, at[APPLY]: on197}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    since = 0
    for f in range(4500):
        if f == 4:
            nds.hold()
        nds.run(1)
        since += "board" in got
        if touch and since in (touch, touch + 4):
            nds.touch(*((128, 96) if since == touch else (None,)))
        if "done" in got:
            break
    got["frames"] = since
    for a in hooks:
        nds.hook("exec", a, None)
    if "done" not in got:
        raise RuntimeError(f"the panels did not all run: {got}, {len(steps)} steps")
    return got, steps


def main() -> int:
    rom = Path(sys.argv[1]).read_bytes()
    t = Tables(Rom(rom))
    at = {k: a for a, k in ff.handlers(rom).items()}
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name: str, g, w) -> None:
        nonlocal failed
        failed += g != w
        print(f"ok   {name}" if g == w else f"FAIL {name}: {g} (predicted {w})", flush=True)

    for n, case in enumerate(BOARDS):
        seed, score, streak, sets, speed, random, touch = case
        panels = [(p, seed >> n + p & 0xFFFF) for p in range(32)] if n % 3 == 0 else []
        got, steps = ran(nds, at, case, panels)
        landed = got["landed"]
        first, cursor, cells, draw = t.board(seed, score, streak, sets)
        name = f"board {n} score {score} streak {streak} sets {sets} speed {speed} random {random}"
        if touch:
            check(f"{name} touched: draws", lcg_draws(seed, landed["lcg"]), OPENING_DRAWS)
            check(f"{name} touched: stops early, on one of its panels",
                  (got["frames"] < 2 * TIMER, landed["panel"] in cells), (True, True))
        else:
            for _ in range(TIMER // max(t.steps[speed], 1)):
                cursor = (draw() if random else cursor + 1) % CELLS
            check(name, landed, {"panel": cells[cursor], "first": first, "random": 0, "lcg": draw.x})
        for (panel, value), (before, after) in zip(panels, steps):
            want = applied(t, before, panel, value, sets, seed)
            if panel in (8, 17):  # the most HP are the stat formula's; the HP lost stay
                side = "foe" if panel == 8 else "player"
                for g, w in zip(after[side], want[side]):
                    w["max"], w["hp"] = g["max"], g["max"] - LOST
            check(f"board {n} panel {panel} draw {value:#x}", after, want)
    print("PASS" if failed == 0 else f"{failed} FAILED")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
