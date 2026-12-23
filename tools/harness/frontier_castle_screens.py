"""The rules of the Battle Castle's two screens (frontier-castle.md, The screens), played with keys: the party and
the set as frontier_castle_award.py makes them, and as the scene's 158 starts the CP (section 23 record 0x48), the
three ranks (0x4B-0x4D) and the first copy's HP and status are set, and 154 (the player's screen) or 157 (the foe's)
is written after 158, then 161. The case's keys are pressed, each held 3 frames and then 40 frames apart, and as 161
starts (the screen has closed) the state is read and checked against the engine's rules
(frontier/castle_screens.cpp): the CP and CP used, the ranks, the first copy's HP, status and item, and W + 0x370 to
0x37F (by foe: looked at, level, summary, moves). The menus keep their cursors between choices, and a refused
choice leaves its menu open. About 6 min. With SHOTS, a folder, both screens before each key and at the end of a case
whose screen did not close; with NAMES, only the cases named, joined by "|".
usage: run.sh frontier_castle_screens.py ROM [SHOTS [NAMES]]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import frontier_castle_award as ca  # noqa: E402
import frontier_castle_set as cs  # noqa: E402
import frontier_flow as ff  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

PLAYER, FOE = 154, 157
RANKS = 2 * 0x4B  # healing, rental, information
USED = ca.CP + 2
LOOKS = 0x370
HELD, GAP, CLOSE = 3, 40, 200

# name, screen, setup (CP, ranks, the first copy's HP as a part of its most, its status), keys, what changes:
# CP spent, ranks after, the first copy's HP full (or as set), its status after, the foe bytes changed, and the item
# it holds (none when not given).
A, D, R, B = "a", "down", "right", "b"
EXIT = [B, B, B, A, A]  # back out of a menu, then EXIT and its YES
CASES = [
    ("heal HP", PLAYER, (100, (1, 1, 1), 0.5, 0), [A, A, A, A, A] + EXIT, 10, (1, 1, 1), True, 0, {}),
    ("heal HP, CP short", PLAYER, (5, (1, 1, 1), 0.5, 0), [A, A, A, A, A] + EXIT, 0, (1, 1, 1), False, 0, {}),
    ("heal HP, full", PLAYER, (100, (1, 1, 1), 1.0, 0), [A, A, A, A, B] + EXIT, 0, (1, 1, 1), True, 0, {}),
    ("restore PP at rank 1", PLAYER, (100, (1, 1, 1), 0.5, 0), [A, A, D, A, A, B] + EXIT, 0, (1, 1, 1), False, 0, {}),
    ("restore all, poisoned", PLAYER, (100, (3, 1, 1), 0.5, ca.POISON), [A, A, D, D, A, A, A] + EXIT, 12, (3, 1, 1),
     True, ca.POISON, {}),
    ("healing rank up", PLAYER, (100, (1, 1, 1), 1.0, 0), [A, A, D, D, D, A, A, A] + EXIT, 100, (2, 1, 1), True, 0,
     {}),
    ("healing rank at 3", PLAYER, (100, (3, 1, 1), 1.0, 0), [A, A, D, D, D, A, A, A] + EXIT, 0, (3, 1, 1), True, 0,
     {}),
    ("rent a berry", PLAYER, (100, (1, 1, 1), 1.0, 0), [A, D, A, A, A, A, A, A] + EXIT, 2, (1, 1, 1), True, 0, {},
     149),
    ("rent the seventh berry", PLAYER, (100, (1, 1, 1), 1.0, 0), [A, D, A, A] + [D] * 6 + [A, A, A, A] + EXIT, 5,
     (1, 1, 1), True, 0, {}, 157),
    ("items at rental rank 1", PLAYER, (100, (1, 1, 1), 1.0, 0), [A, D, A, D, A, A, B] + EXIT, 0, (1, 1, 1), True, 0,
     {}),
    ("rent an item at rank 2", PLAYER, (100, (1, 2, 1), 1.0, 0), [A, D, A, D, A, A, A, A, A] + EXIT, 10, (1, 2, 1),
     True, 0, {}, 221),
    ("rental rank up", PLAYER, (100, (1, 1, 1), 1.0, 0), [A, D, A, D, D, A, A, A] + EXIT, 100, (1, 2, 1), True, 0,
     {}),
    ("rental rank up from 2", PLAYER, (200, (1, 2, 1), 1.0, 0), [A, D, A, D, D, A, A, A] + EXIT, 150, (1, 3, 1),
     True, 0, {}),
    ("check", FOE, (100, (1, 1, 1), 1.0, 0), [A, A, A, A] + EXIT, 1, (1, 1, 1), True, 0, {0: 1}),
    ("check twice", FOE, (100, (1, 1, 1), 1.0, 0), [A, A, A, A, A, A, A, A] + EXIT, 1, (1, 1, 1), True, 0, {0: 1}),
    ("level +5", FOE, (100, (1, 1, 1), 1.0, 0), [A, D, A, A, A, A] + EXIT, 1, (1, 1, 1), True, 0, {4: 1}),
    ("level -5", FOE, (100, (1, 1, 1), 1.0, 0), [A, D, A, D, A, A, A] + EXIT, 15, (1, 1, 1), True, 0, {4: 2}),
    ("level +5, then -5", FOE, (100, (1, 1, 1), 1.0, 0), [A, D, A, A, A, A, A, A, A, D, A, A, A] + EXIT, 16,
     (1, 1, 1), True, 0, {}),
    ("summary", FOE, (100, (1, 1, 1), 1.0, 0), [A, D, D, A, A, A, A] + EXIT, 2, (1, 1, 1), True, 0, {8: 1}),
    ("summary twice", FOE, (100, (1, 1, 1), 1.0, 0), [A, D, D, A, A, A, A, A, A, A, B] + EXIT, 2, (1, 1, 1), True,
     0, {8: 1}),
    ("moves at rank 1", FOE, (100, (1, 1, 1), 1.0, 0), [A, D, D, A, D, A, A, B] + EXIT, 0, (1, 1, 1), True, 0, {}),
    ("information rank up", FOE, (100, (1, 1, 1), 1.0, 0), [A, D, D, A, D, D, A, A, A] + EXIT, 50, (1, 1, 2), True,
     0, {}),
    ("information rank at 2", FOE, (100, (1, 1, 2), 1.0, 0), [A, D, D, A, D, D, A, A, A] + EXIT, 0, (1, 1, 2), True,
     0, {}),
    ("moves at rank 2", FOE, (100, (1, 1, 2), 1.0, 0), [A, D, D, A, D, A, A, A] + EXIT, 5, (1, 1, 2), True, 0,
     {12: 1}),
]


def ran(nds: Nds, at: dict, case: tuple, shots: Path | None) -> dict:
    name, screen, (cp, ranks, part, status), keys = case[:4]
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {"on": False, "set": False, "read": None}

    def on73(addr, size):
        if got["on"]:
            return
        got["on"] = True
        for v, x in ((0x4003, 0), (0x40BD, 0), (0x4002, 0), (0x4005, 1), (0x4006, 2)):
            nds.w16(sc.variable(v), x)
        given = b"".join(words(ca.GIVE, sp, lv, item, 0x8000) for sp, lv, item in ca.GIVEN)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, given + words(504, cs.SCENE) + bytes([cs.CASTLE]) +
                  words(ca.END))

    def on158(addr, size):
        if got["set"]:
            return
        got["set"] = True
        w, s23 = nds.u32(cs.WORK), ca.tw.section(nds, 23)
        nds.w16(s23 + ca.CP, cp)
        nds.w16(s23 + USED, 0)
        for k, r in enumerate(ranks):
            nds.w16(s23 + RANKS + 2 * k, r)
        e = ca.entry(nds, w, 0)
        most = ca.battle_values(nds, e)[ca.MAX_HP]
        ca.set_values(nds, e, max(1, int(most * part)), status)
        got.update(w=w, s23=s23, most=most, hp=max(1, int(most * part)))
        ctx = nds.register("r0")
        pc = next(a for a in (nds.u32(ctx + 4 * k) for k in range(16))
                  if 0x02000000 <= a < 0x02400000 and nds.u16(a - 2) == ca.FOE_PARTY)
        nds.write(pc, words(screen, ca.RESULT, 0x8002, ca.END))

    def on161(addr, size):
        if got["read"] is not None or not got["set"]:
            return
        w, s23 = got["w"], got["s23"]
        v = ca.battle_values(nds, ca.entry(nds, w, 0))
        got["read"] = {"cp": nds.u16(s23 + ca.CP), "used": nds.u16(s23 + USED),
                       "ranks": tuple(nds.u16(s23 + RANKS + 2 * k) for k in range(3)),
                       "hp": v[ca.HP], "status": v[ca.STATUS], "looks": list(nds.read(w + LOOKS, 16)),
                       "item": ca.struct.unpack_from("<H", ca.de.sections(nds.read(ca.entry(nds, w, 0), 0x88))["A"],
                                                     2)[0]}

    hooks = {sc.handler(nds, 73): on73, at[ca.FOE_PARTY]: on158, at[ca.RESULT]: on161}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(300):
        if f == 4:
            nds.hold()
        nds.run(1)
        if got["set"]:
            break
    nds.run(120)
    for i, k in enumerate(keys):
        if shots:
            nds.run(2, render=2)
            nds.screenshot(shots / f"{name.replace(' ', '_').replace(',', '')}_{i:02}.png", "both")
        nds.hold(k)
        nds.run(HELD)
        nds.hold()
        nds.run(GAP)
    for _ in range(CLOSE):
        nds.run(1)
        if got["read"] is not None:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    if shots and got["read"] is None:
        nds.run(2, render=2)
        nds.screenshot(shots / f"{name.replace(' ', '_').replace(',', '')}_end.png", "both")
    return got


def main() -> int:
    at = {k: a for a, k in ff.handlers(Path(sys.argv[1]).read_bytes()).items()}
    shots = Path(sys.argv[2]) if len(sys.argv) > 2 else None
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for case in [c for c in CASES if len(sys.argv) < 4 or c[0] in sys.argv[3].split('|')]:
        name, _, (cp, *_), _, spent, ranks, healed, status, looks = case[:9]
        item = case[9] if len(case) > 9 else 0
        got = ran(nds, at, case, shots)
        r = got["read"]
        if r is None:
            failed += 1
            print(f"FAIL {name}: the screen did not close", flush=True)
            continue
        want_looks = [0] * 16
        for at_byte, v in looks.items():
            want_looks[at_byte] = v
        checks = [("CP", r["cp"], cp - spent), ("CP used", r["used"], spent), ("ranks", r["ranks"], ranks),
                  ("HP", r["hp"], got["most"] if healed else got["hp"]), ("status", r["status"], status),
                  ("foe bytes", r["looks"], want_looks), ("item", r["item"], item)]
        bad = [(n, g, w) for n, g, w in checks if g != w]
        failed += bool(bad)
        print(f"{'FAIL' if bad else 'ok  '} {name}: " + ", ".join(f"{n} {g}" + (f" (predicted {w})" if g != w else "")
                                                       for n, g, w in checks), flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
