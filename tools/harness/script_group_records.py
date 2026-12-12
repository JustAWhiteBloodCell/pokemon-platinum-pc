"""Command 541, the group records of save section 17 (script-commands/500-599.md, Command 541), from the house state
of script_commands.py: as the test-bed script's 73 starts, section 17 (the save, block 0 - 0x14, + 0x14 + the word at
save + 0x2002C + 16 x 17: six records of 0x2C bytes, the group name at +0, the leader's at +0x10, 8 characters each,
the gender at +0x20, a byte at +0x21, an id at +0x24 and a word at +0x28) is written for the case, and the test-bed
script after 73 is rewritten to the case's 541s and a cry. The record event (0x0206D3E4), the main MT's draw
(0x0201D35C, its return) and the routine that puts a string in a word slot (0x0200B448) are hooked; the explainer
named them. Keys go to mode 4's name entry from frame 160, as script_naming.py's. Checked, each from a fresh load:
- mode 0 (X, V): V = 1 when record X is in use, 0 when its group name or its leader's starts with 0xFFFF;
- mode 1 (X, V): V = 1 when record X equals record 1 in names, gender, +0x21 and id; the word at +0x28 is not compared;
- modes 2 and 3 (X, slot): the slot gets record X's group name, or its leader's;
- mode 5 (X): record 1 becomes a copy of record X, with one record event of kind 4 only while record 1 was empty;
- mode 6: record 0 gets the player's name, gender, 2 at +0x21, one MT draw as its id and one step of the second LCG
  (x 0x6C078965 + 1) from the id at +0x28, its group name kept; record 1 becomes its copy; one event of kind 0x14;
- mode 4 (V): the name entry; a new name gives 0 and becomes record 0's group name, a name record 2 already has gives
  2 and record 0 is kept, nothing typed gives 1.
About 3 min. usage: run.sh script_group_records.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

SAVE = 0x0227E1B0 - 0x14
GROUPS, RECORD, RECORDS = 17, 0x2C, 6
GROUP = 541
EVENT, MT_DRAW, PUT = 0x0206D3E4, 0x0201D35C, 0x0200B448
SCREEN_OPEN = 160
EMPTY = [0xFFFF] + [0] * 7
ARNG_MUL, ARNG_ADD, MASK = 0x6C078965, 1, 0xFFFFFFFF


def record(group=EMPTY, leader=EMPTY, gender=0, b21=0, ident=0, word=0) -> bytes:
    pad = lambda n: (list(n) + [0xFFFF] + [0] * 8)[:8] if n is not EMPTY else EMPTY  # noqa: E731
    return words(*pad(group), *pad(leader)) + bytes([gender, b21, 0, 0]) + struct.pack("<II", ident, word)


def ran(nds: Nds, script: bytes, records: dict, keys=()) -> dict:
    """records: index to bytes, written as 73 starts."""
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    frame, got = [0], {"cries": [], "events": [], "draws": [], "puts": []}
    section = SAVE + 0x14 + nds.u32(SAVE + 0x2002C + 16 * GROUPS)
    got["section"] = section

    def on73(a, n):
        for i, r in records.items():
            nds.write(section + RECORD * i, r)
        got["before"] = nds.read(section, RECORD * RECORDS)
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script + words(76, 0x8004, 0, 2))

    def ondraw(a, n):
        back = nds.register("r14") & ~1
        if back not in hooks:
            hooks[back] = lambda a2, n2: got["draws"].append(nds.register("r0"))
            nds.hook("exec", back, hooks[back])

    def put(a, n):
        s = nds.register("r2")
        k = nds.u16(s + 2)
        got["puts"].append((nds.register("r1"), list(struct.unpack(f"<{k}H", nds.read(s + 8, 2 * k)))))

    hooks = {sc.handler(nds, 73): on73, sc.handler(nds, GROUP): lambda a, n: got.setdefault("541", frame[0]),
             EVENT: lambda a, n: got["events"].append(nds.register("r1")), MT_DRAW: ondraw, PUT: put,
             sc.CRY: lambda a, n: got["cries"].append(nds.register("r0"))}
    for a, f in list(hooks.items()):
        nds.hook("exec", a, f)
    nds.hold("a")
    plan = {SCREEN_OPEN + 20 * i: k for i, k in enumerate(keys)}
    for f in range(700):
        frame[0] = f
        if f == 4:
            nds.hold()
        if f in plan:
            nds.hold(plan[f])
        elif f - 4 in plan:
            nds.hold()
        nds.run(1)
        if got["cries"]:
            break
    for a in hooks:
        nds.hook("exec", a, None)
    got["after"] = nds.read(section, RECORD * RECORDS)
    return got


def rec(data: bytes, i: int) -> bytes:
    return data[RECORD * i:RECORD * (i + 1)]


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name, ok, got):
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    full = record([0x12C, 0x12D], [0x130], 1, 2, 0x12345678, 0x9ABCDEF0)
    g = ran(nds, words(GROUP, 0, 2, 0x8004), {2: record()})
    check("mode 0: an empty record, 0", g["cries"] == [0], g["cries"])
    g = ran(nds, words(GROUP, 0, 2, 0x8004), {2: full})
    check("mode 0: a record in use, 1", g["cries"] == [1], g["cries"])
    g = ran(nds, words(GROUP, 0, 2, 0x8004), {2: record([0x12C])})
    check("mode 0: a group name and no leader's: empty, 0", g["cries"] == [0], g["cries"])
    other = record([0x12C, 0x12D], [0x130], 1, 2, 0x12345679, 0x9ABCDEF0)
    g = ran(nds, words(GROUP, 1, 3, 0x8004), {1: full, 3: other})
    check("mode 1: another id", g["cries"] == [0], g["cries"])
    g = ran(nds, words(GROUP, 1, 3, 0x8004), {1: full, 3: full[:0x28] + bytes(4)})
    check("mode 1: another word at +0x28 only", g["cries"] == [1], g["cries"])
    g = ran(nds, words(GROUP, 2, 2, 1, GROUP, 3, 2, 2), {2: full})
    check("modes 2 and 3: the names in word slots 1 and 2", g["puts"][-2:] == [(1, [0x12C, 0x12D]), (2, [0x130])],
          g["puts"])
    g = ran(nds, words(GROUP, 5, 4, GROUP, 5, 4), {1: record(), 4: full})
    check("mode 5: record 1 a copy of 4, one event of kind 4", rec(g["after"], 1) == full and g["events"] == [4],
          (rec(g["after"], 1).hex(), g["events"]))
    g = ran(nds, words(GROUP, 6), {0: record([0x12C]), 1: record()})
    r0 = rec(g["after"], 0)
    ident, word = struct.unpack_from("<II", r0, 0x24)
    leader = list(struct.unpack_from("<8H", r0, 0x10))
    name = list(struct.unpack_from("<8H", nds.read(sc.PROFILE, 16)))
    check("mode 6: record 0 from the player, one MT draw, record 1 its copy, event 0x14",
          rec(g["after"], 1) == r0 and g["draws"] == [ident] and r0[0x21] == 2 and r0[0x20] == nds.u8(sc.GENDER) and
          list(struct.unpack_from("<2H", r0, 0)) == [0x12C, 0xFFFF] and g["events"] == [0x14],
          {"draws": [hex(d) for d in g["draws"]], "id": hex(ident), "word": hex(word), "leader": [hex(c) for c in leader],
           "profile": [hex(c) for c in name], "gender": r0[0x20], "b21": r0[0x21], "events": g["events"]})
    check("mode 6: the word at +0x28 one step of the second LCG from the id", word == (ident * ARNG_MUL + ARNG_ADD) & MASK,
          (hex(ident), hex(word)))
    g = ran(nds, words(GROUP, 4, 0x8004), {}, ["a", "a", "start", "a"])
    typed = list(struct.unpack_from("<8H", rec(g["after"], 0), 0))
    check("mode 4: a new name, 0 and record 0's group name", g["cries"] == [0] and typed[1] == 0xFFFF and
          typed[0] not in (0, 0xFFFF), (g["cries"], [hex(c) for c in typed]))
    g = ran(nds, words(GROUP, 4, 0x8004), {2: record(typed[:1], [0x130])}, ["a", "a", "start", "a"])
    check("mode 4: a name record 2 has, 2 and record 0 kept", g["cries"] == [2] and rec(g["after"], 0) ==
          rec(g["before"], 0), (g["cries"], rec(g["after"], 0)[:4].hex()))
    g = ran(nds, words(GROUP, 4, 0x8004), {}, ["start", "a"])
    check("mode 4: nothing typed, 1", g["cries"] == [1] and rec(g["after"], 0) == rec(g["before"], 0), g["cries"])
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
