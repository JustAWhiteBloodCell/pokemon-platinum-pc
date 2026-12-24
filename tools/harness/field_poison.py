#!/usr/bin/env python3
"""Poison in the field (docs/re/field-movement.md, Poison), from box_deposit.py's start: the test-bed script gives
the Pokémon with 150 (and an egg with 151 for f), then the members' status (battle values + 0x88), HP (+ 0x8E) and
friendship (section A + 0x0C) are set in the save's party, and the player walks left and right in the house. At each
step's tile change the members' HP and status are read; script 2003 is seen by 0x0203E880 with r1 2003, the party
routine by its start (0x02054B04), and 331 by its handler. Each case from a fresh load. Checked:
a. one member, poison, 20 HP: over 12 steps it loses 1 HP on every 4th step, and the party routine runs on those
   steps only (seen the frame before the tile changes); no script;
b. the same with bad poison (0x80);
c. three members with poison at 2 HP: on the same 4th step all reach 1 HP, script 2003 starts, and after it (B
   every 30 frames) each has status 0 and HP 1; one member at 2 HP with friendship 100, 200 or 3 (set in party slot
   0: a section rewritten in another slot was taken as a bad egg) ends with 95, 190 or 0;
d. one member with poison at 1 HP: on the first 4th step script 2003 starts, the HP stays 1 and the status is 0
   after it; 331 is not run and the player stands where the script started;
f. a member at 0 HP with poison, one at 20 HP with poison and an egg with poison: after 8 steps only the second
   lost HP (2); the first and the egg are unchanged.
About 4 min. usage: run.sh field_poison.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import battle_turns as bt  # noqa: E402
import box_deposit as bd  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402

START_SCRIPT, POISON_SCRIPT, PARTY_ROUTINE = 0x0203E880, 2003, 0x02054B04
POISON, BAD_POISON = 0x08, 0x80
STATUS, HP = 0, 3  # u16 places in the battle values (saves.md, Party entry)
FRIENDSHIP = 0x0C  # section A
WALK_FRAMES, TURN_FRAMES, AFTER_FRAMES, B_EVERY = 1500, 48, 600, 30
STRIDE = 4


def entry_at(slot: int) -> int:
    return bt.PARTY + bt.ENTRY * slot


def values(nds: Nds, slot: int) -> list[int]:
    at = entry_at(slot)
    return bt.crypt(list(struct.unpack_from("<50H", nds.read(at + 0x88, 100))), nds.u32(at))


def set_member(nds: Nds, slot: int, status: int, hp: int, friendship: int | None = None) -> None:
    at, pid = entry_at(slot), nds.u32(entry_at(slot))
    v = values(nds, slot)
    v[STATUS], v[STATUS + 1], v[HP] = status & 0xFFFF, status >> 16, hp
    nds.write(at + 0x88, struct.pack("<50H", *bt.crypt(v, pid)))
    if friendship is not None:
        e = nds.read(at, bt.ENTRY)
        _, _, check = struct.unpack_from("<IHH", e)
        halves = bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)
        raw = bytearray(struct.pack("<64H", *halves))
        a = 32 * bt.ORDERS[(pid >> 13 & 31) % 24].index("A")
        raw[a + FRIENDSHIP] = friendship
        halves = list(struct.unpack("<64H", raw))
        check = sum(halves) & 0xFFFF
        nds.write(at + 6, struct.pack("<H", check))
        nds.write(at + 8, struct.pack("<64H", *bt.crypt(halves, check)))


def friendship(nds: Nds, slot: int) -> int:
    at = entry_at(slot)
    e = nds.read(at, bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", e)
    raw = struct.pack("<64H", *bt.crypt(list(struct.unpack_from("<64H", e, 8)), check))
    return raw[32 * bt.ORDERS[(pid >> 13 & 31) % 24].index("A") + FRIENDSHIP]


def member(nds: Nds, slot: int) -> tuple[int, int]:
    v = values(nds, slot)
    return v[STATUS] | v[STATUS + 1] << 16, v[HP]


def walk(nds: Nds, slots: int, steps: int) -> dict:
    """Steps left and right until `steps` are taken or 2003 starts; then B every B_EVERY frames for AFTER_FRAMES."""
    tile = lambda: nds.read(sc.PLAYER_RECORD + 0x58, 4) + nds.read(sc.PLAYER_RECORD + 0x60, 4)
    got = {"hp": [], "routine": [], "started": None, "331": False}
    taken = [0]

    def on_start(addr, size):
        if nds.register("r1") == POISON_SCRIPT and got["started"] is None:
            got["started"] = taken[0]

    nds.hook("exec", START_SCRIPT, on_start)
    nds.hook("exec", PARTY_ROUTINE, lambda a, s: got["routine"].append(taken[0]))
    nds.hook("exec", sc.handler(nds, 331), lambda a, s: got.__setitem__("331", True))
    last = tile()
    for f in range(WALK_FRAMES):
        nds.hold("left" if (f // TURN_FRAMES) % 2 == 0 else "right")
        nds.run(1)
        if tile() != last:
            last = tile()
            taken[0] += 1
            got["hp"].append([member(nds, s)[1] for s in range(slots)])
            if taken[0] == steps or got["started"] is not None:
                break
    got["tile"] = tile()
    for f in range(AFTER_FRAMES):
        if f % B_EVERY == 0:
            nds.hold("b")
        elif f % B_EVERY == STRIDE:
            nds.hold()
        nds.run(1)
    nds.hold()
    got["tile after"] = tile()
    got["members"] = [member(nds, s) for s in range(slots)]
    got["friendship"] = [friendship(nds, s) for s in range(slots)]
    for a in (START_SCRIPT, PARTY_ROUTINE, sc.handler(nds, 331)):
        nds.hook("exec", a, None)
    return got


def drops(hp: list[list[int]], slot: int, start: int) -> list[int]:
    """The steps (1-based) on which the slot's HP fell."""
    seen, out = start, []
    for i, row in enumerate(hp):
        if row[slot] < seen:
            out.append(i + 1)
        seen = row[slot]
    return out


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=bd.ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

    for name, status in (("a. poison", POISON), ("b. bad poison", BAD_POISON)):
        bd.start(nds, [387], [])
        set_member(nds, 0, status, 20)
        got = walk(nds, 1, 12)
        d = drops(got["hp"], 0, 20)
        ok = (len(d) == 3 and d[1] - d[0] == STRIDE and d[2] - d[1] == STRIDE and got["hp"][-1][0] == 17
              and got["routine"] == [x - 1 for x in d] and got["started"] is None)
        check(f"{name}: 1 HP on every 4th step", ok, (d, got["routine"], got["hp"][-1], len(got["hp"])))

    bd.start(nds, [387, 390, 393], [])
    for slot in range(3):
        set_member(nds, slot, POISON, 2)
    got = walk(nds, 3, 12)
    ok = got["started"] is not None and got["started"] in got["routine"] and got["members"] == [(0, 1)] * 3
    check("c. three at 2 HP: on the same 4th step 2003, all cured at 1 HP", ok,
          (got["started"], got["routine"], got["members"]))
    bands = []
    for f in (100, 200, 3):
        bd.start(nds, [387], [])
        set_member(nds, 0, POISON, 2, f)
        bands.append(walk(nds, 1, 12)["friendship"][0])
    check("c. friendship 100, 200 and 3 at the end: 95, 190 and 0", bands == [95, 190, 0], bands)

    bd.start(nds, [387], [])
    set_member(nds, 0, POISON, 1)
    got = walk(nds, 1, 12)
    ok = (got["started"] is not None and got["started"] == got["routine"][0] and got["members"] == [(0, 1)]
          and not got["331"] and got["tile after"] == got["tile"])
    check("d. the only member at 1 HP: 2003, no white-out", ok,
          (got["started"], got["routine"], got["members"], got["331"], got["tile"] == got["tile after"]))

    # Two given with 150, then an egg with 151.
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    script = b"".join(sc.words(bd.GIVE, s, 5, 0, bd.TAKEN) for s in (387, 390)) + sc.words(151, 387, 11, bd.END)

    def write(addr, size):
        nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

    nds.hook("exec", sc.handler(nds, 73), write)
    bd.keys(nds, f"a:{bd.OPENED}")
    nds.hook("exec", sc.handler(nds, 73), None)
    egg_before = values(nds, 2)
    set_member(nds, 0, POISON, 0)
    set_member(nds, 1, POISON, 20)
    set_member(nds, 2, POISON, egg_before[HP])
    egg_set = values(nds, 2)
    got = walk(nds, 3, 8)
    ok = (got["members"][0] == (POISON, 0) and got["members"][1] == (POISON, 18) and values(nds, 2) == egg_set)
    check("f. 0 HP and an egg unchanged", ok, (got["members"], values(nds, 2) == egg_set))
    nds.close()
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
