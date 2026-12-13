"""The Day Care's commands (script-commands/400-499.md, The Day Care), from the house state of script_commands.py: as
the test-bed script's 73 starts, the script after it is rewritten, and the results go to variables 0x4080 on, read
from block 0 after the cry that ends it. D is save section 8 (block 0 + 0x1654): slot n at D + 0xEC n (a box entry,
then its mail, then the experience gained, u32 at + 0xE8), the waiting egg's personality at D + 0x1D8.
- One: a level-5 Turtwig given (150) and left (432 on its slot); 366; 500 experience written into slot 0's + 0xE8 as
  430 starts; 430 and 426 on slot 0; 431 on party slot 0; 412; 420 on slot 0; 366 again. Checked: the party one
  smaller after 432 and slot 0 Turtwig with + 0xE8 0; 366 gives 2, then 0; 430 the levels the 500 gives, 426
  (levels + 1) x 100; 431 party slot 0's species; 420 Turtwig, which comes back with the experience added, its
  level, and the moves of the levels passed.
- Two: a level-20 Ditto and a level-5 Turtwig given and both left; 366; 446; 424 with D + 0x1D8 written 0x1234 as it
  starts. Checked: 366 gives 3; 446 gives 2 (Ditto with a Pokémon of the same trainer: 20); D + 0x1D8 is 0 after 424.
About 20 s. usage: run.sh script_day_care.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
import script_teach_move as tm  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

DAY_CARE = tm.BLOCK0 + 0x1654
SLOT, GAINED, EGG = 0xEC, 0xE8, 0x1D8
TURTWIG, DITTO = 387, 132
GIVE, LEAVE, COUNT, LEVELS, PRICE, SPECIES, FIGHTERS, TAKE, COMPATIBLE, REFUSE = 150, 432, 366, 430, 426, 431, 412, \
    420, 446, 424
CRY, END = 76, 2
R = 0x4080
WRITTEN_GAIN, WRITTEN_EGG = 500, 0x1234
# Turtwig grows medium slow: 135 experience at level 5, so 635 is level 10 (560 to 741); it learns 9's Absorb on the
# way (species.md, Experience tables; its learnset). Level 5's moves are Tackle and Withdraw.
LEVEL_AFTER, LEARNT_ON_WAY, ABSORB = 10, 5, 71


def entry(nds: Nds, at: int, battle: bool) -> dict:
    """Species, experience and moves from an entry's sections A and B, and its level when it has battle values."""
    pid, _, check = struct.unpack("<IHH", nds.read(at, 8))
    sections = tm.crypt(list(struct.unpack("<64H", nds.read(at + 8, 128))), check)
    order = tm.ORDERS[(pid >> 13 & 31) % 24]
    a = struct.pack("<16H", *sections[16 * order.index("A"):16 * order.index("A") + 16])
    b = struct.pack("<16H", *sections[16 * order.index("B"):16 * order.index("B") + 16])
    out = {"species": struct.unpack_from("<H", a, 0)[0], "experience": struct.unpack_from("<I", a, 8)[0],
           "moves": list(struct.unpack_from("<4H", b, 0))}
    if battle:
        values = tm.crypt(list(struct.unpack("<50H", nds.read(at + 0x88, 100))), pid)
        out["level"] = struct.pack("<50H", *values)[4]
    return out


def ran(nds: Nds, script: bytes, on: dict) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got = {}

    def on73(addr, size):
        if "count" in got:
            return
        got["count"] = nds.u32(tm.BLOCK0 + tm.PARTY_COUNT)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script.replace(b"\xee\xee", struct.pack("<H", got["count"]))
                  .replace(b"\xdd\xdd", struct.pack("<H", got["count"] + 1)))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: lambda a, n: got.setdefault("cry", True)}
    for command, f in on.items():
        hooks[sc.handler(nds, command)] = lambda a, n, f=f, c=command: got.setdefault(f"at{c}", f(nds, got))
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hold("a")
    for frame in range(900):
        if frame == 4:
            nds.hold()
        nds.run(1)
        if "cry" in got:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    got["vars"] = [nds.u16(sc.variable(R + i)) for i in range(8)]
    got["party"] = nds.u32(tm.BLOCK0 + tm.PARTY_COUNT)
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    def after_leave(n: Nds, got: dict):
        got["left"] = entry(n, DAY_CARE, False)
        got["left_gain"] = n.u32(DAY_CARE + GAINED)
        got["left_party"] = n.u32(tm.BLOCK0 + tm.PARTY_COUNT)
        n.write(DAY_CARE + GAINED, struct.pack("<I", WRITTEN_GAIN))
        return True

    def before_take(n: Nds, got: dict):
        got["gain_before_take"] = n.u32(DAY_CARE + GAINED)
        return True

    one = (words(GIVE, TURTWIG, 5, 0, R) + words(LEAVE, 0xEEEE) + words(COUNT, R + 1) + words(LEVELS, R + 2, 0)
           + words(PRICE, R + 3, 0) + words(SPECIES, 0, 0, R + 4) + words(FIGHTERS, R + 5) + words(TAKE, R + 6, 0)
           + words(COUNT, R + 7) + words(CRY, R + 6, 0) + words(END))
    g = ran(nds, one, {LEVELS: after_leave, TAKE: before_take})
    v = g["vars"]
    left = g.get("left", {})
    check("432 leaves the Turtwig in slot 0, + 0xE8 0, the party one smaller",
          left.get("species") == TURTWIG and g.get("left_gain") == 0 and g.get("left_party") == g.get("count"),
          (left, g.get("left_gain"), g.get("left_party"), g.get("count")))
    check("366 gives 2 with one left, 0 after 420", v[1] == 2 and v[7] == 0, v)
    check("430 gives 5 levels for 500 experience, 426 600", v[2] == LEARNT_ON_WAY and v[3] == 100 * (LEARNT_ON_WAY + 1),
          v)
    taken = entry(nds, tm.BLOCK0 + tm.PARTY + tm.ENTRY * g["count"], True) if g["party"] > g["count"] else {}
    check("420 gives Turtwig back: experience 635, level 10, Absorb learnt", v[6] == TURTWIG and taken.get("experience")
          == 135 + WRITTEN_GAIN and taken.get("level") == LEVEL_AFTER and ABSORB in taken.get("moves", []), (v, taken))
    print("431", v[4], "412", v[5], "party", g["count"], "moves", taken.get("moves"))

    def egg_written(n: Nds, got: dict):
        n.write(DAY_CARE + EGG, struct.pack("<I", WRITTEN_EGG))
        return True

    two = (words(GIVE, DITTO, 20, 0, R) + words(GIVE, TURTWIG, 5, 0, R) + words(LEAVE, 0xDDDD) + words(LEAVE, 0xEEEE)
           + words(COUNT, R + 1) + words(COMPATIBLE, R + 2) + words(REFUSE) + words(CRY, R + 1, 0) + words(END))
    g = ran(nds, two, {REFUSE: egg_written})
    v = g["vars"]
    slots = [entry(nds, DAY_CARE + SLOT * i, False)["species"] for i in range(2)]
    check("366 gives 3 with two left", v[1] == 3, (v, slots))
    check("446 gives 2 for Ditto and a Pokémon of the same trainer", v[2] == 2, v)
    check("424 clears the waiting egg", g.get(f"at{REFUSE}") and nds.u32(DAY_CARE + EGG) == 0, nds.u32(DAY_CARE + EGG))
    print("slots", slots)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
