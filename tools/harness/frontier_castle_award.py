"""The Battle Castle's CP for a battle won and the work after it (frontier-castle.md, Castle Points; The party's
copies), from a new single-mode set as frontier_castle_set.py makes it, after 150 gives the party a level-50
Turtwig, a level-60 Chimchar and a level-40 Piplup holding Leftovers. The copies are checked first: levels 50, 50
and 40, no held items, the real party's Piplup still holding its item. As the scene's 158 starts, each case sets
the copies' HP and status (party W + 0x28, the entries' battle values), the PP noted (W + 0x394, so that the team has
used a chosen number), the foe levels (W + 0x374) and the CP record (section 23 record 0x48), and writes after 158:
160 27, 160 28, then 161, as which starts the state is read. Checked against the engine's rules
(frontier/castle.cpp):
- 160 27: the CP rise by each copy standing 3, and 3 more at full HP, 2 at half or more, else 1, and 1 with no
  status, half being the most halved and rounded down; 8, 6 or 4 for PP used up to 5, 10 or 15; 7 a raised foe; at least 1. A fainted copy sets W + 0x12;
- 160 28: a fainted copy at 1 HP, no status, the PP noted equal to the PP now, and W + 0x370 to 0x37F all 0.
About 1 min. usage: run.sh frontier_castle_award.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import day_care_egg as de  # noqa: E402
import frontier_castle_set as cs  # noqa: E402
import frontier_flow as ff  # noqa: E402
import script_commands as sc  # noqa: E402
import script_tower_work as tw  # noqa: E402
from menu_medicine import crypt  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

FOE_PARTY, CASES, RESULT, END, GIVE = 158, 160, 161, 1, 150
GIVEN = [(387, 50, 0), (390, 60, 0), (393, 40, 234)]  # species, level, item
REAL = 0x0227E1B0 + 0xA0  # the party's entry 0 (script_teach_move.py)
LEVEL_HALF = 2
AWARD, AFTER = 27, 28
PARTY, FAINTED, NOTED, LOOKS = 0x28, 0x12, 0x394, 0x370
ENTRY_FIRST, ENTRY_SIZE, VALUES = 8, 0xEC, 0x88
STATUS, HP, MAX_HP = 0, 3, 4
CP = 2 * 0x48
POISON = 0x08
TEAM = 3

# Each case: per copy (HP as a fraction of the most, or 0 for fainted, and the status), the PP used, the foe levels.
CASES_RUN = [
    ("mixed", [(1.0, 0), (0, 0), (0.75, POISON)], 6, [0, 1, 0]),
    ("all full", [(1.0, 0), (1.0, 0), (1.0, 0)], 4, [0, 0, 0]),
    ("low, raised", [(0.3, 0), (0.5, POISON), (1.0, 0)], 12, [1, 1, 0]),
    ("lowered", [(1.0, 0), (1.0, 0), (1.0, 0)], 0, [2, 2, 2]),
    ("odd half", [(0.5, 0), (0.49, 0), (1.0, 0)], 11, [0, 0, 0]),
    ("much PP", [(0.9, 0), (1.0, 0), (0.2, 0)], 20, [0, 0, 0]),
    ("all fainted", [(0, 0), (0, 0), (0, 0)], 30, [0, 0, 0]),
]


def entry(nds: Nds, w: int, k: int) -> int:
    return nds.u32(w + PARTY) + ENTRY_FIRST + ENTRY_SIZE * k


def battle_values(nds: Nds, at: int) -> list:
    return crypt(list(struct.unpack("<50H", nds.read(at + VALUES, 100))), nds.u32(at))


def set_values(nds: Nds, at: int, hp: int, status: int) -> None:
    v = battle_values(nds, at)
    v[HP], v[STATUS], v[STATUS + 1] = hp, status, 0
    nds.write(at + VALUES, struct.pack("<50H", *crypt(v, nds.u32(at))))


def pp_now(nds: Nds, at: int) -> list:
    return list(de.sections(nds.read(at, 0x88))["B"][8:12])


def predicted(copies: list, used: int, levels: list) -> int:
    award = 0
    for hp, most, status in copies:
        if hp == 0:
            continue
        award += 3 + (3 if hp == most else 2 if hp >= most // 2 else 1) + (status == 0)
    award += next((p for top, p in ((5, 8), (10, 6), (15, 4)) if used <= top), 0)
    return max(award + 7 * levels.count(1), 1)


def ran(nds: Nds, at: dict, case: tuple) -> dict:
    _, plan, used, levels = case
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {"on": False, "set": False, "read": None}

    def on73(addr, size):
        if got["on"]:
            return
        got["on"] = True
        for v, x in ((0x4003, 0), (0x40BD, 0), (0x4002, 0), (0x4005, 1), (0x4006, 2)):
            nds.w16(sc.variable(v), x)
        given = b"".join(words(GIVE, sp, lv, item, 0x8000) for sp, lv, item in GIVEN)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, given + words(504, cs.SCENE) + bytes([cs.CASTLE]) + words(END))

    def on158(addr, size):
        if got["set"]:
            return
        got["set"] = True
        w = nds.u32(cs.WORK)
        got["levels"] = [battle_values(nds, entry(nds, w, k))[LEVEL_HALF] & 0xFF for k in range(TEAM)]
        got["items"] = [struct.unpack_from("<H", de.sections(nds.read(entry(nds, w, k), 0x88))["A"], 2)[0]
                        for k in range(TEAM)]
        got["real item"] = struct.unpack_from("<H", de.sections(nds.read(REAL + 2 * ENTRY_SIZE, 0x88))["A"], 2)[0]
        copies = []
        for k, (part, status) in enumerate(plan):
            e = entry(nds, w, k)
            most = battle_values(nds, e)[MAX_HP]
            hp = 0 if part == 0 else max(1, int(most * part))
            set_values(nds, e, hp, status)
            copies.append((hp, most, status))
        now = [pp_now(nds, entry(nds, w, k)) for k in range(TEAM)]
        noted = [list(p) for p in now]
        noted[0][0] += used  # the PP noted, `used` above the PP now
        for k in range(TEAM):
            nds.write(w + NOTED + 8 * k, struct.pack("<4H", *noted[k]))
        nds.write(w + LOOKS, bytes([1, 0, 1, 0]) + bytes(levels + [0]) + bytes([0, 1, 0, 0]) + bytes([1, 1, 0, 0]))
        s23 = tw.section(nds, 23)
        nds.w16(s23 + CP, 100)
        got["copies"], got["w"], got["s23"] = copies, w, s23
        ctx = nds.register("r0")
        pc = next(a for a in (nds.u32(ctx + 4 * k) for k in range(16))
                  if 0x02000000 <= a < 0x02400000 and nds.u16(a - 2) == FOE_PARTY)
        nds.write(pc, words(CASES) + bytes([AWARD, 0, 0]) + words(0x8000, CASES) + bytes([AFTER, 0, 0]) +
                  words(0x8001, RESULT, 0x8002, END))

    def on161(addr, size):
        if got["read"] is not None or not got["set"]:
            return
        w = got["w"]
        got["read"] = {
            "cp": nds.u16(got["s23"] + CP), "fainted": nds.u8(w + FAINTED),
            "hp": [battle_values(nds, entry(nds, w, k))[HP] for k in range(TEAM)],
            "status": [battle_values(nds, entry(nds, w, k))[STATUS] for k in range(TEAM)],
            "noted": [list(struct.unpack("<4H", nds.read(w + NOTED + 8 * k, 8))) for k in range(TEAM)],
            "pp": [pp_now(nds, entry(nds, w, k)) for k in range(TEAM)],
            "looks": nds.read(w + LOOKS, 16).hex()}

    hooks = {sc.handler(nds, 73): on73, at[FOE_PARTY]: on158, at[RESULT]: on161}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(300):
        if f == 4:
            nds.hold()
        nds.run(1)
        if got["read"] is not None:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    if got["read"] is None:
        raise RuntimeError(f"161 did not run: {got}")
    return got


def main() -> int:
    at = {k: a for a, k in ff.handlers(Path(sys.argv[1]).read_bytes()).items()}
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for case in CASES_RUN:
        got = ran(nds, at, case)
        r, copies = got["read"], got["copies"]
        award = predicted(copies, case[2], case[3])
        checks = [
            ("copy levels", got["levels"], [min(lv, 50) for _, lv, _ in GIVEN]),
            ("copy items", got["items"], [0] * TEAM),
            ("real Piplup's item", got["real item"], GIVEN[2][2]),
            ("award", r["cp"] - 100, award),
            ("fainted mark", r["fainted"], int(any(hp == 0 for hp, _, _ in copies))),
            ("hp after", r["hp"], [max(hp, 1) for hp, _, _ in copies]),
            ("status after", r["status"], [0] * TEAM),
            ("PP noted", r["noted"], r["pp"]),
            ("foe marks", r["looks"], "00" * 16),
        ]
        for name, g, w in checks:
            ok = g == w
            failed += not ok
            print(f"{'ok  ' if ok else 'FAIL'} {case[0]} {name}: {g}" + ("" if ok else f" (predicted {w})"), flush=True)
        print(f"     copies set (HP, most, status): {copies}", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
