"""The Battle Castle's Rest and resume (frontier-castle.md, The saved challenge; 160's cases), from a new single-mode
set as frontier_castle_award.py makes it. As the scene's 158 starts, the copies get a chosen HP, status, PP and held
item, and W a battle, a streak and a set cleared, and the scene goes on with 160's cases 19, 31, 34, 35, 39, 10 and 9,
then 153, 151 1 and 152 1, as a player who rests and comes back. Checked against the engine's rules
(frontier/castle.cpp):
- 31 leaves its variable; 34 and 35 give 0; 39 gives the byte at section 23 + 0x1621 (as 0, then 1), and sets it;
- 10 writes the challenge record (section 23 + 0x8E0, cleared before) by its layout and the streak's record, and 9
  then gives 1;
- 151 1 and 152 1 bring back the mode, battle, streak, sets cleared, slots, trainers, the foe's sets and the copies'
  HP, PP, status and items, and note no PP.
About 1 min. usage: run.sh frontier_castle_rest.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import day_care_egg as de  # noqa: E402
import frontier_castle_award as ca  # noqa: E402
import frontier_castle_set as cs  # noqa: E402
import frontier_flow as ff  # noqa: E402
import script_commands as sc  # noqa: E402
import script_tower_work as tw  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

MAKE, NEW_SET, FREE, COPY, SETS_CLEARED = 151, 152, 153, 61, 19
STREAK_RECORD, RECORD, VISITED, RECORD_BYTES = 2 * 0x47, 0x8E0, 0x1621, 0x74
BATTLE, STREAK, SETS, SLOTS = 3, 17, 2, [0, 1, 2]
# Each case's result, copied out of the scene's 0x8000: 31's after 19 put the sets cleared there.
OUT = {31: 0x4010, 34: 0x4011, 35: 0x4012, 39: 0x4013, 9: 0x4014}
COPIES = [(20, 0, [3, 0, 0, 0], 0), (1, ca.POISON, [1, 2, 0, 0], 234), (33, 0, [0, 0, 0, 0], 149)]


def put_box_part(nds: Nds, at: int, item: int, pp: list) -> None:
    """The entry's held item and PP, encrypted again under its new checksum."""
    raw = nds.read(at, 0x88)
    pid, _, check = struct.unpack_from("<IHH", raw)
    data = bytearray(struct.pack("<64H", *de.tm.crypt(list(struct.unpack_from("<64H", raw, 8)), check)))
    order = de.tm.ORDERS[(pid >> 13 & 31) % 24]
    struct.pack_into("<H", data, 32 * order.index("A") + 2, item)
    data[32 * order.index("B") + 8:32 * order.index("B") + 12] = bytes(pp)
    halves = list(struct.unpack("<64H", data))
    check = sum(halves) & 0xFFFF
    nds.w16(at + 6, check)
    nds.write(at + 8, struct.pack("<64H", *de.tm.crypt(halves, check)))


def copies(nds: Nds, w: int) -> list:
    out = []
    for k in range(ca.TEAM):
        at = ca.entry(nds, w, k)
        v = ca.battle_values(nds, at)
        parts = de.sections(nds.read(at, 0x88))
        out.append((v[ca.HP], v[ca.STATUS] | v[ca.STATUS + 1] << 16, list(parts["B"][8:12]),
                    struct.unpack_from("<H", parts["A"], 2)[0]))
    return out


def work(nds: Nds, w: int) -> dict:
    head = nds.read(w + 0x10, 0x18)
    return {"mode": head[0], "battle": head[1], "streak": struct.unpack_from("<H", head, 4)[0],
            "sets cleared": struct.unpack_from("<H", head, 6)[0], "slots": list(head[0x14:0x17]),
            "trainers": list(struct.unpack("<14H", nds.read(w + cs.TRAINERS, 28))),
            "foe sets": list(struct.unpack("<3H", nds.read(w + cs.SET_IDS, 6))), "copies": copies(nds, w)}


def record(w: dict) -> bytes:
    out = bytearray(RECORD_BYTES)
    out[0], out[1], out[3:6] = w["mode"] | 8, w["battle"], bytes(w["slots"])
    struct.pack_into("<14H", out, 6, *w["trainers"])
    for k, (hp, status, pp, item) in enumerate(w["copies"]):
        struct.pack_into("<H", out, 0x22 + 2 * k, hp)
        out[0x2A + 4 * k:0x2E + 4 * k] = bytes(pp)
        struct.pack_into("<I", out, 0x3C + 4 * k, status)
        struct.pack_into("<H", out, 0x4C + 2 * k, item)
        struct.pack_into("<H", out, 0x54 + 2 * k, w["foe sets"][k])
    return bytes(out)


def ran(nds: Nds, at: dict, visited: int) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {}

    def on73(_addr, _size):
        if "on" in got:
            return
        got["on"] = True
        for v, x in ((0x4003, 0), (0x40BD, 0), (0x4002, 0), (0x4005, 1), (0x4006, 2)):
            nds.w16(sc.variable(v), x)
        given = b"".join(words(ca.GIVE, sp, lv, item, 0x8000) for sp, lv, item in ca.GIVEN)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, given + words(504, cs.SCENE) + bytes([cs.CASTLE]) + words(1))

    def on158(_addr, _size):
        if "set" in got:
            return
        w, s23 = nds.u32(cs.WORK), tw.section(nds, 23)
        for k, (hp, status, pp, item) in enumerate(COPIES):
            ca.set_values(nds, ca.entry(nds, w, k), hp, status)
            put_box_part(nds, ca.entry(nds, w, k), item, pp)
        nds.write(w + 0x11, bytes([BATTLE]))
        nds.w16(w + 0x14, STREAK)
        nds.w16(w + 0x16, SETS)
        nds.write(s23 + RECORD, bytes(RECORD_BYTES))
        nds.write(s23 + VISITED, bytes([visited]))
        nds.w16(s23 + STREAK_RECORD, 0)
        got["set"], got["s23"] = work(nds, w), s23
        ctx = nds.register("r0")
        pc = next(a for a in (nds.u32(ctx + 4 * k) for k in range(16))
                  if 0x02000000 <= a < 0x02400000 and nds.u16(a - 2) == ca.FOE_PARTY)
        cases = b"".join(words(ca.CASES) + bytes([c, 0, 0]) + words(0x8000)
                         + (words(COPY, OUT[c], 0x8000) if c in OUT else b"")
                         for c in (SETS_CLEARED, 31, 34, 35, 39, 10, 9))
        nds.write(pc, cases + words(FREE, MAKE, 1, 0, 0, 0, 0, 0x8001, NEW_SET, 1, ca.RESULT, 0x8002, 1))

    def on153(_addr, _size):
        if "set" in got and "rested" not in got:
            got["rested"] = {"record": nds.read(got["s23"] + RECORD, RECORD_BYTES).hex(),
                             "streak": nds.u16(got["s23"] + STREAK_RECORD), "visited": nds.u8(got["s23"] + VISITED),
                             "variables": {c: nds.u16(sc.variable(v)) for c, v in OUT.items()}}

    def on161(_addr, _size):
        if "rested" in got and "back" not in got:
            w = nds.u32(cs.WORK)
            got["back"], got["noted"] = work(nds, w), nds.read(w + ca.NOTED, 24).hex()

    hooks = {sc.handler(nds, 73): on73, at[ca.FOE_PARTY]: on158, at[FREE]: on153, at[ca.RESULT]: on161}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for f in range(400):
        if f == 4:
            nds.hold()
        nds.run(1)
        if "back" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    if "back" not in got:
        raise RuntimeError(f"161 did not run: {got}")
    return got


def main() -> int:
    at = {k: a for a, k in ff.handlers(Path(sys.argv[1]).read_bytes()).items()}
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0
    for visited in (0, 1):
        got = ran(nds, at, visited)
        before, rested = got["set"], got["rested"]
        checks = [("the copies as set", before["copies"], [(h, s, p, i) for h, s, p, i in COPIES]),
                  ("variables", rested["variables"], {31: SETS, 34: 0, 35: 0, 39: visited, 9: 1}),
                  ("visited after", rested["visited"], 1), ("streak record", rested["streak"], STREAK),
                  ("record", rested["record"], record(before).hex()), ("PP noted", got["noted"], "00" * 24)]
        checks += [(f"resumed {k}", got["back"][k], v) for k, v in before.items()]
        for name, g, w in checks:
            ok = g == w
            failed += not ok
            print(f"{'ok  ' if ok else 'FAIL'} visited {visited} {name}: {g}" + ("" if ok else f" (predicted {w})"),
                  flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
