"""A Battle Tower battle (frontier-scripts.md, The Battle Tower's battle), from the house state of script_commands.py: the test-bed script gives
three Pokémon (frontier_castle_award.GIVEN), makes the work block in mode 0 with the generator and trainers
(frontier_tower_team.py), and runs 504 and 708 5. As the scene's first 132 starts, W + 0x2A gets the picks and the
command is overwritten with `132 0x28 0 v`, 135, `136 0x800C`, `61 0x4050 0x800C`, 1. Logged: the battle type that
0x02051D8C gets, the set-up's AI words, each foe species as it comes in (its HP set to 1 when it does, the player's
battler kept at 200), the player's lead level, 136's result, and every byte of the save that differs between 135's start
and the end. Then the first seed again with the player's battler held at 1 HP, and seed 0x55AA55AA with the level 40
member picked first. A battle that does not end stops after 30,000 frames. About 10 min.
usage: run.sh frontier_tower_battle.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import frontier_castle_award as ca  # noqa: E402
import frontier_flow as ff  # noqa: E402
import script_commands as sc  # noqa: E402
import script_tower_set as ts  # noqa: E402
import script_tower_work as tw  # noqa: E402
from battle_force import BATTLERS, BATTLER_SIZE  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

TOWER_SCENE, CASE, FOE_TEAM, START, RESULT, COPY, END = 5, 132, 0x28, 135, 136, 61, 1
OUT, PICKS, SETUP, MONS, MON_BYTES = 0x4050, 0x2A, 0x8D0, 0x78 + 0x30, 0x38
TYPE_AT, SAVE_BYTES = 0x02051D8C, 0x20000
HP, MAX_HP, LEVEL = 0x4C, 0x50, 0x34
SEEDS = [0x12345678, 0x0BADF00D, 0x01020304, 0x55AA55AA]
LOSE_SEED = 0x12345678  # run again with the player's battler at 1 HP and the foe's kept whole
ORDER = [1, 0, 2]  # the party slots picked: the level 60 one leads
WATER_ORDER = [2, 1, 0]  # the level 40 water one leads, for the foes' type-score pick
WATER_SEED = 0x55AA55AA


def sections(nds: Nds) -> list:
    return sorted((tw.section(nds, n) - tw.SAVE, n) for n in range(40))


def where(secs: list, off: int) -> str:
    base, n = max((b, k) for b, k in secs if b <= off) if any(b <= off for b, _ in secs) else (0, -1)
    return f"s{n}+{off - base:#x}"


def ran(nds: Nds, at: dict, seed: int, lose: bool = False, order: list = ORDER) -> None:
    got = {"fs": None, "done": False, "types": [], "foes": [], "lead": None, "w": None}

    def on73(addr, size):
        if got["fs"] is not None:
            return
        got["fs"] = nds.u32(nds.register("r0") + tw.FIELD_SYSTEM)
        nds.w16(sc.variable(OUT), 0xFFFF)
        rec = tw.section(nds, 23) + ts.POINTS
        nds.write(rec + 4, seed.to_bytes(4, "little"))
        nds.write(rec + 8, (nds.u16(rec + 8) & ~(1 << 8)).to_bytes(2, "little"))
        given = b"".join(words(ca.GIVE, sp, lv, item, 0x8000) for sp, lv, item in ca.GIVEN)
        pre = words(tw.MAKE, 0, 0, tw.TOWER, ts.SEED, 0, 0x8004, tw.TOWER, ts.TRAINERS, 0, 0x8004)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, given + pre + words(ff.CLOSE_MAP, ff.FRONTIER) +
                  bytes([TOWER_SCENE]) + words(ff.END))

    def on132(addr, size):
        if got["done"]:
            return
        got["done"] = True
        w = got["w"] = nds.u32(got["fs"] + tw.WORK)
        nds.write(w + PICKS, bytes(order + [0xFF]))
        ctx = nds.register("r0")
        pc = next(a for a in (nds.u32(ctx + 4 * k) for k in range(16))
                  if 0x02000000 <= a < 0x02400000 and nds.u16(a - 2) == CASE)
        nds.write(pc - 2, words(CASE, FOE_TEAM, 0, 0x8000, START, RESULT, 0x800C, COPY, OUT, 0x800C, END))

    def on135(addr, size):
        if "before" not in got:
            got["before"] = nds.read(tw.SAVE, SAVE_BYTES)
            w = got["w"]
            got["team"] = [nds.u16(w + MONS + MON_BYTES * k) for k in range(3)]
            got["records"] = [nds.read(w + MONS + MON_BYTES * k, MON_BYTES).hex() for k in range(3)]

    def on_type(addr, size):
        got["types"].append(nds.register("r1"))

    hooks = {sc.handler(nds, 73): on73, at[CASE]: on132, at[START]: on135, TYPE_AT: on_type}
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    last, ai = 0, None
    f = 0
    for f in range(30000):
        nds.hold("a") if f % 60 < 6 else nds.hold()
        nds.run(1)
        if "team" not in got:
            continue
        if ai is None and got["w"] and nds.u32(got["w"] + SETUP):
            s = nds.u32(got["w"] + SETUP)
            ai = [nds.u32(s + 0x34 + 0x34 * i) for i in range(4)]
        b1, b0 = BATTLERS + BATTLER_SIZE, BATTLERS
        sp = nds.u16(b1)
        if sp in got["team"] and sp != last and nds.u16(b1 + HP):
            got["foes"].append(sp)
            last = sp
        if sp in got["team"] and not lose and nds.u16(b1 + HP) > 1:
            nds.w16(b1 + HP, 1)
        if sp in got["team"] and lose and nds.u16(b1 + HP):
            nds.w16(b1 + HP, nds.u16(b1 + MAX_HP))
        if sp in got["team"] and got["lead"] is None:
            got["lead"] = (nds.u16(b0), nds.u8(b0 + LEVEL), [nds.u16(b0 + 0xC + 2 * j) for j in range(4)],
                           list(nds.read(b0 + 0x24, 2)))
        if nds.u16(b0 + HP) and nds.u16(b0 + MAX_HP):
            nds.w16(b0 + HP, 1 if lose else nds.u16(b0 + MAX_HP))
        if nds.u16(sc.variable(OUT)) != 0xFFFF:
            break
    after = nds.read(tw.SAVE, SAVE_BYTES)
    diffs = [i for i in range(SAVE_BYTES) if got.get("before", after)[i] != after[i]]
    runs, secs = [], sections(nds)
    for d in diffs:
        if runs and d <= runs[-1][1] + 4:
            runs[-1][1] = d
        else:
            runs.append([d, d])
    for a in hooks:
        nds.hook("exec", a, None)
    print(f"{'losing ' if lose else ''}seed {seed:#x}: frames {f}; types {[hex(t) for t in got['types']]}; AI words {ai}; team {got.get('team')}")
    print(f"  records {got.get('records')}")
    print(f"  foes in order {got['foes']}; lead (species, level, moves, types) {got['lead']}; 136 gave "
          f"{nds.u16(sc.variable(OUT))}")
    print(f"  save runs changed: {[(where(secs, a), b - a + 1) for a, b in runs]}", flush=True)


def main() -> int:
    rom_bytes = Path(sys.argv[1]).read_bytes()
    by = ff.handlers(rom_bytes)
    at = {k: a for a, k in by.items()}
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    for seed in SEEDS:
        ran(nds, at, seed)
    ran(nds, at, LOSE_SEED, lose=True)
    ran(nds, at, WATER_SEED, order=WATER_ORDER)
    return 0


if __name__ == "__main__":
    sys.exit(main())
