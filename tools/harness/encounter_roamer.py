"""Roaming Pokémon (encounters.md, Roaming Pokémon), from the house state of script_commands.py. Section 25's six records of 20
bytes lie at + 0xD0: zone, IVs, personality (u32), species, HP (u16), level, status, active.
`make`: as script_roamer.py, `540 S` as the test-bed script's 73 starts, with the field generator pinned to a seed
then, read at the cry. Checked: the personality is draws 1 and 2 (the first the low half) and the IVs draws 3 and 4 (15
bits each); then the zone is the entry draw / 2260 of the table at 0x020EFB44 (29 u32), drawn again while that is the
zone of entry 0 or the player's previous zone (+ 0xCC; + 0xC8 is the present one), with the two written and the first
draw giving entries 0, 1, 2 and 3; and no other draw is made. Section 25's other changed bytes are printed.
`move`: the records are written active in chosen zones, their entries (bytes at + 0x148) and the two zones too, and the
player walks from Twinleaf up onto Route 201 with the generator pinned as 0x02070430 starts; read as it returns.
Checked against `moved`: the present zone goes to + 0xCC and the new one to + 0xC8 when they differ; each active roamer
in order draws; draw >> 12 of 0 jumps as a new one does, else it goes to a neighbour, drawn again while that is the
previous zone, and with one neighbour that is, jumps. With no roamer active, or flag 0x967 set as the live zone changes,
nothing changes.
`meet`: from encounter_date.py's grass state (Turtwig at level 5 leading), records written with chosen zones and levels,
one step onto grass with the generator pinned. Checked: past the general and the rate check, with a roamer in the zone,
a draw of 0x8000 or more meets it, as its record has it, and a lower one an ordinary Pokémon; with two a further draw
picks; a repel keeps off one of a level below the lead's.
`after`: such a battle won or left, the generator pinned as 0x02246034 starts. Checked: one won against is no longer
active; one left keeps its HP and status and every active roamer of the zone jumps; after an ordinary one they do so
when a draw / 656 is below 30.
`ways`: which routines a script's warp and a door reach: 0x02070430, or 0x02070494, which keeps the zone alone.
`caught`: a Master Ball in place of that end, with every draw's return address till the player stands in the field.
Prints numbers only. usage: run.sh encounter_roamer.py ROM make|move|meet|after|caught|ways
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import berry_clock as bc  # noqa: E402
import encounter_date as date  # noqa: E402
import script_commands as sc  # noqa: E402
import script_roamer as roam  # noqa: E402
import script_surf_encounters as surf  # noqa: E402
from battle_force import BATTLE_RNG, BATTLERS, BATTLER_SIZE  # noqa: E402
from battle_turns import BAG_BALLS, BAG_BUTTON, BALL_AT, BALL_POCKET, PARTY, USE_BUTTON  # noqa: E402
from battle_wild import FIELD, SEED_LR, STEPS  # noqa: E402
from nds import ROOT, Nds, lcg_draws, lcg_next  # noqa: E402
from script_commands import words  # noqa: E402

SEEDS = (0x12345678, 0x1, 0xCAFEF00D)
PRESENT, PREVIOUS, AREA = 0xC8, 0xCC, 0x160  # in section 25: the player's zones for the roamers; the part compared
INDICES, ACTIVE = 0x148, 0x12  # each roamer's entry of the zone table, a byte; the record's active byte
NEIGHBOURS = 0x020EFBB8  # by entry: a count and up to five entries, u16
ENTERED = 0x02070430  # the routine that moves them as a zone is entered
NOTED, ALL_JUMP = 0x02070494, 0x0206C354  # that keeps the player's zone alone; that makes every one jump
STAY = 0x967  # the flag that holds them
TOWN, BELOW = 411, (111, 866)  # Twinleaf, two tiles below Route 201 (342)
DOOR = (105, 875)  # there, into zone 412
REPEL, HALF = 0x8073, 0x8000
ROAMER_IVS, ROAMER_PERSONALITY, ROAMER_HP = 0x15555555, 0x10203040, 7
FOE_HP, FOE_PERSONALITY = 0x4C, 0x68  # in the battler
AFTER_BATTLE = 0x02246034  # the routine after a wild battle
RUN_BUTTON, END_TRIES = (128, 178), 90  # as battle_turns.py touches it; rounds of 40 frames
MASTER_BALL, CATCH_TAPS = 1, 250  # the item; taps of A at most until a catch is over
PARALYSED = 0x40  # the status byte
UNTOUCHED = 999  # written as the previous zone
DIVISOR = 2260  # 0xFFFF / 29 + 1
IVS = 0x7FFF
MASK = 0x3FFFFFFF  # the six IVs of the packed word


def base(nds: Nds) -> int:
    return roam.SAVE + 0x14 + nds.u32(roam.SAVE + 0x2002C + 16 * roam.SECTION)


def record(nds: Nds, s: int) -> dict:
    raw = nds.read(base(nds) + roam.RECORDS + roam.RECORD_SIZE * s, roam.RECORD_SIZE)
    zone, ivs, personality, species, hp, level, status, active = struct.unpack("<IIIHHBBBx", raw)
    return dict(zone=zone, ivs=ivs, personality=personality, species=species, hp=hp, level=level, status=status,
                active=active)


def draws(seed: int, n: int) -> list[int]:
    out, x = [], seed
    for _ in range(n):
        x = lcg_next(x)
        out.append(x >> 16)
    return out


def lcg_after(seed: int, n: int) -> int:
    for _ in range(n):
        seed = lcg_next(seed)
    return seed


def made(nds: Nds, s: int, seed: int, zones: tuple[int, int] | None) -> dict:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    got: dict = {"log": []}

    def on73(addr, size):
        if "zone" not in got:
            at = base(nds)
            for where, zone in zip((PRESENT, PREVIOUS), zones or ()):
                nds.w32(at + where, zone)
            got["zones"] = nds.u32(at + PRESENT), nds.u32(at + PREVIOUS)
            got["avoid"], got["index"] = got["zones"][1], 0
            got["zone"], got["before"] = nds.u32(roam.LIVE_ZONE), nds.read(at, AREA)
            nds.write(nds.u32(nds.register("r0") + 8) + 2,
                      struct.pack("<HB", roam.ROAM, s) + words(roam.CRY, 1, 0, 2))
            nds.w32(FIELD, seed)

    def on_cry(addr, size):
        if "record" not in got:
            got["record"], got["end"] = record(nds, s), nds.u32(FIELD)
            after = nds.read(base(nds), AREA)
            own = range(roam.RECORDS + roam.RECORD_SIZE * s, roam.RECORDS + roam.RECORD_SIZE * (s + 1))
            got["changed"] = [(hex(i), got["before"][i], after[i]) for i in range(AREA)
                              if i not in own and got["before"][i] != after[i]]

    def wrote(addr, size):
        if "zone" in got and "record" not in got:
            got["log"].append((nds.register("r14"), nds.u32(FIELD)))

    hooks = {sc.handler(nds, 73): on73, sc.CRY: on_cry}
    for a, f in hooks.items():
        nds.hook("exec", a, f)
    nds.hook("write", FIELD, wrote, size=4)
    nds.hold("a")
    for f in range(30):
        if "record" in got:
            break
        if f == 4:
            nds.hold()
        nds.run(1)
    for a in hooks:
        nds.hook("exec", a, None)
    nds.hook("write", FIELD, None, size=4)
    nds.hold()
    return got


def zone_table(nds: Nds) -> list[int]:
    return [nds.u32(roam.ZONE_TABLE + 4 * k) for k in range(roam.ZONES)]


def seed_with_zone(index: int, then: int) -> int:
    """A seed whose draws 5 and 6, the first two for the zone, give these entries of the table."""
    return next(s for s in range(1, 1 << 20) if [v // DIVISOR for v in draws(s, 6)[4:]] == [index, then])


def make(nds: Nds) -> int:
    nds.load(str(sc.HOUSE))
    table = zone_table(nds)
    # (roamer, seed, the two zones written as the present and the previous, or None to leave them)
    cases = [(s, seed, None) for s in range(roam.RECORD) for seed in SEEDS[:1 + (s == 0) * 2]]
    cases += [(0, seed_with_zone(k, 9), (table[1], table[2])) for k in (0, 1, 2, 3)]
    failed = 0
    for s, seed, zones in cases:
        got = made(nds, s, seed, zones)
        if "record" not in got:
            failed += 1
            print(f"FAILED: {s} {seed:08x}: no cry", flush=True)
            continue
        d, r, n = draws(seed, 40), got["record"], 4
        while table[d[n] // DIVISOR] in (got["avoid"], table[got["index"]]):
            n += 1
        ok = {"personality": r["personality"] == d[0] | d[1] << 16,
              "ivs": r["ivs"] & MASK == (d[2] & IVS) | (d[3] & IVS) << 15,
              "zone": r["zone"] == table[d[n] // DIVISOR], "draws": got["end"] == lcg_after(seed, n + 1)}
        failed += not all(ok.values())
        print(f"{'ok' if all(ok.values()) else 'FAILED'}: {s} {seed:08x} zones {got['zones']} table draws "
              f"{[v // DIVISOR for v in d[4:7]]} zone {r['zone']} hp {r['hp']} {ok} changed {got['changed']}", flush=True)
    print(f"{failed} failed", flush=True)
    return failed


def neighbours(nds: Nds) -> list[list[int]]:
    rows = [struct.unpack("<6H", nds.read(NEIGHBOURS + 12 * k, 12)) for k in range(roam.ZONES)]
    return [list(row[1:1 + row[0]]) for row in rows]


def moved(table: list[int], near: list[list[int]], indices: dict[int, int], avoid: int, seed: int) -> tuple[dict, int]:
    """The rule: each active roamer's new index, and the generator after."""
    x, out = seed, {}

    def draw() -> int:
        nonlocal x
        x = lcg_next(x)
        return x >> 16

    def jump(at: int) -> int:
        k = draw() // DIVISOR
        while table[k] in (avoid, table[at]):
            k = draw() // DIVISOR
        return k

    for s, at in sorted(indices.items()):
        row = near[at]
        if draw() >> 12 == 0:
            out[s] = jump(at)
        elif len(row) == 1:
            out[s] = row[0] if table[row[0]] != avoid else jump(at)
        else:
            k = row[draw() // (0xFFFF // len(row) + 1)]
            while table[k] == avoid:
                k = row[draw() // (0xFFFF // len(row) + 1)]
            out[s] = k
    return out, x


def below_route(nds: Nds) -> None:
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    script = words(190, TOWN, 0, *BELOW, 0) + words(2)
    nds.hook("exec", sc.handler(nds, 73), lambda a, n: nds.write(nds.u32(nds.register("r0") + 8) + 2, script))
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(400)
    nds.hook("exec", sc.handler(nds, 73), None)


def crossed(nds: Nds, table, indices: dict[int, int], present: int, seed: int, flag: bool) -> dict:
    nds.checkpoint("below-201", below_route, sc.HOUSE, TOWN, BELOW)
    at = base(nds)
    for s in range(roam.RECORD):
        where = at + roam.RECORDS + roam.RECORD_SIZE * s
        nds.write(where, bytes(roam.RECORD_SIZE))
        if s in indices:
            nds.w32(where, table[indices[s]])
            nds.write(where + ACTIVE, b"\x01")
        nds.write(at + INDICES + s, bytes([indices.get(s, 0)]))
    nds.w32(at + PRESENT, present)
    nds.w32(at + PREVIOUS, UNTOUCHED)
    got: dict = {"from": nds.u32(roam.LIVE_ZONE)}

    def changed(addr, size):  # not before: with it set the player stays in Twinleaf
        if nds.u32(roam.LIVE_ZONE) != got["from"]:
            bc.set_flag(nds, STAY)

    if flag:
        nds.hook("write", roam.LIVE_ZONE, changed, size=4)

    def leave(addr, size):
        if "zones" not in got:
            got["end"], got["words"] = nds.u32(FIELD), (nds.u32(at + PRESENT), nds.u32(at + PREVIOUS))
            got["indices"] = {s: nds.u8(at + INDICES + s) for s in indices}
            got["zones"] = {s: record(nds, s)["zone"] for s in indices}

    def enter(addr, size):
        if "to" not in got:
            got["to"] = nds.u32(roam.LIVE_ZONE)
            nds.w32(FIELD, seed)
            got["back"] = nds.register("r14") & ~1
            nds.hook("exec", got["back"], leave)

    nds.hook("exec", ENTERED, enter)
    nds.hold("up")
    for _ in range(120):
        nds.run(1)
        if "zones" in got:
            break
    nds.hold()
    nds.hook("exec", ENTERED, None)
    nds.hook("write", roam.LIVE_ZONE, None, size=4)
    if "back" in got:
        nds.hook("exec", got["back"], None)
    else:  # never entered: what the crossing left
        leave(0, 0)
        got["to"], got["end"] = nds.u32(roam.LIVE_ZONE), seed
    return got


def move(nds: Nds) -> int:
    nds.load(str(sc.HOUSE))
    table, near = zone_table(nds), neighbours(nds)
    town, route = TOWN, table[0]
    jumps = next(s for s in range(1, 1 << 20) if draws(s, 1)[0] >> 12 == 0)
    # Of index 1 (five neighbours) one is avoided; index 21 has one neighbour, 20, avoided or not.
    cases = [({0: 1}, table[2], seed, False) for seed in range(100, 106)]
    cases += [({0: 1}, table[2], jumps, False), ({3: 21}, table[20], 7, False), ({3: 21}, town, 7, False),
              ({0: 0, 1: 9, 4: 27, 5: 16}, table[23], 11, False), ({0: 0, 1: 9, 4: 27, 5: 16}, route, 12, False),
              ({}, table[2], 5, False), ({0: 1, 2: 5}, table[2], 100, True)]
    failed = 0
    for indices, present, seed, flag in cases:
        got = crossed(nds, table, indices, present, seed, flag)
        avoid = present if present != route else UNTOUCHED
        want, end = (indices, seed) if flag else moved(table, near, indices, avoid, seed)
        still = flag or not indices
        words_want = (present, UNTOUCHED) if still or present == route else (route, present)
        ok = (got.get("indices") == want and got.get("zones") == {s: table[k] for s, k in want.items()}
              and got.get("end") == end and got.get("words") == words_want and got["to"] == route
              and "back" in got)
        failed += not ok
        print(f"{'ok' if ok else 'FAILED'}: {indices} present {present} seed {seed:x} flag {flag} wants {want} "
              f"{words_want} {end:08x}: {got}", flush=True)
    print(f"{failed} failed", flush=True)
    return failed


def ways(nds: Nds, door: tuple[int, int]) -> int:
    """Which of the routines a script's warp into Twinleaf and a walk through a door there reach."""
    failed = 0
    seen: list[str] = []
    for a, name in ((ENTERED, "moves"), (NOTED, "keeps"), (ALL_JUMP, "all jump")):
        nds.hook("exec", a, lambda addr, size, name=name: seen.append(name))
    nds.load(str(sc.HOUSE))
    sc.keys(nds, sc.TO_HER)
    script = words(190, TOWN, 0, door[0], door[1] + 1, 0) + words(2)
    nds.hook("exec", sc.handler(nds, 73), lambda a, n: nds.write(nds.u32(nds.register("r0") + 8) + 2, script))
    nds.hold("a")
    nds.run(4)
    nds.hold()
    nds.run(400)
    nds.hook("exec", sc.handler(nds, 73), None)
    for what, keys, zone in (("a script's warp", (), TOWN), ("a door", ("up",), None)):
        nds.hold(*keys)
        nds.run(30 if keys else 1)
        nds.hold()
        nds.run(300 if keys else 1)
        now = nds.u32(roam.LIVE_ZONE)
        ok = (now == zone if zone else now != TOWN) and len(seen) > 0
        failed += not ok
        print(f"{'ok' if ok else 'FAILED'}: {what}: zone {now}: {seen}", flush=True)
        seen.clear()
    for a in (ENTERED, NOTED, ALL_JUMP):
        nds.hook("exec", a, None)
    print(f"{failed} failed", flush=True)
    return failed


def met(nds: Nds, grass, roamers: dict[int, tuple[int, int]], repel: int, seed: int, hp: int = ROAMER_HP,
        status: int = 0, balls: bool = False) -> dict:
    """One step onto grass with the roamers (record: its zone's entry, its level) and the generator pinned."""
    date.reach(nds, "grass", grass)
    at = base(nds)
    for s in range(roam.RECORD):
        where = at + roam.RECORDS + roam.RECORD_SIZE * s
        nds.write(where, bytes(roam.RECORD_SIZE))
        if s in roamers:
            entry, level = roamers[s]
            nds.write(where, struct.pack("<IIIHHBBBx", zone_table(nds)[entry], ROAMER_IVS, ROAMER_PERSONALITY + s,
                                         roam.KINDS[s][0], hp, level, status, 1))
            nds.write(at + INDICES + s, bytes([entry]))
    nds.write(date.BLOCK0 + REPEL, bytes([repel]))
    nds.write(STEPS, bytes([date.PAST_GATE]))
    if balls:
        nds.write(BAG_BALLS, struct.pack("<4H", MASTER_BALL, 9, 0, 0))
    got: dict = {"met": False}

    def pin(addr, size):
        if "pinned" not in got:
            got["pinned"] = True
            nds.w32(FIELD, seed)

    def seeded(addr, size):
        if nds.register("r14") == SEED_LR and not got["met"]:
            got["met"], got["state"] = True, nds.u32(FIELD)
            got["draws"] = lcg_draws(seed, got["state"], 2000)

    def wrote(addr, size):
        if "pinned" in got and not got["met"]:
            got.setdefault("log", []).append(f"{nds.register('r14'):08x}")

    nds.hook("exec", surf.CHECK, pin)
    nds.hook("write", BATTLE_RNG, seeded, size=4)
    nds.hook("write", FIELD, wrote, size=4)
    nds.hold("right")
    nds.run(surf.TAP)
    nds.hold()
    nds.run(400)
    nds.hook("exec", surf.CHECK, None)
    nds.hook("write", BATTLE_RNG, None, size=4)
    nds.hook("write", FIELD, None, size=4)
    foe = BATTLERS + BATTLER_SIZE
    if got["met"]:
        got["species"], got["level"] = nds.u16(foe), nds.u8(foe + surf.LEVEL)
        got["hp"], got["personality"] = nds.u16(foe + FOE_HP), nds.u32(foe + FOE_PERSONALITY)
    got["log"] = got.get("log", [])[:8]
    return got


def meet_seed(wants: list) -> int:
    """A seed whose draws each fit: (low, high) bounds of the draw, the high one past it."""
    x = 0
    while True:
        x += 1
        if all(lo <= d < hi for d, (lo, hi) in zip(draws(x, len(wants)), wants)):
            return x


def meet(nds: Nds) -> int:
    nds.load(date.STATES / "grass-jit.dst")
    grass = (nds.u32(date.BLOCK0 + date.ZONE_AT), *date.tile(nds))
    here, away = 0, 1  # entries of the zone table: Route 201, where the grass is, and another
    easy, no, yes, first, second = (0, 5 * 656), (0, HALF), (HALF, 0x10000), (0, HALF), (HALF, 0x10000)
    lead = 5
    # (what, roamers, repel, the draws' bounds, the record met or None for an ordinary one or "nothing")
    cases = [
        ("one here, the top bit set", {3: (here, 30)}, 0, [easy, easy, yes], 3),
        ("one here, the draw at 0x8000's edge", {3: (here, 30)}, 0, [easy, easy, (HALF, HALF + 64)], 3),
        ("one here, just below it", {3: (here, 30)}, 0, [easy, easy, (HALF - 64, HALF)], None),
        ("one elsewhere", {3: (away, 30)}, 0, [easy, easy, yes], None),
        ("two here, the first", {1: (here, 30), 4: (here, 31)}, 0, [easy, easy, yes, first], 1),
        ("two here, the second", {1: (here, 30), 4: (here, 31)}, 0, [easy, easy, yes, second], 4),
        ("the general check fails", {3: (here, 30)}, 0, [(60 * 656, 65536), easy, yes], "nothing"),
        ("a repel, the level the lead's", {3: (here, lead)}, 100, [easy, easy, yes], 3),
        ("a repel, a level below", {3: (here, lead - 1)}, 100, [easy, easy, yes], "nothing")]
    failed = 0
    for what, roamers, repel, wants, want in cases:
        got = met(nds, grass, roamers, repel, meet_seed(wants))
        if want == "nothing":
            ok = not got["met"]
        elif want is None:
            ok = got["met"] and got["species"] not in [k[0] for k in roam.KINDS]
        else:
            ok = (got["met"] and got["species"] == roam.KINDS[want][0] and got["level"] == roamers[want][1]
                  and got["hp"] == ROAMER_HP and got["personality"] == ROAMER_PERSONALITY + want)
        failed += not ok
        print(f"{'ok' if ok else 'FAILED'}: {what}: wants {want}: {got}", flush=True)
    print(f"{failed} failed", flush=True)
    return failed


def ended(nds: Nds, how: str, seed: int) -> dict:
    """The battle played to its end, the generator pinned as AFTER_BATTLE starts and all read as it returns."""
    at = base(nds)
    got: dict = {}

    def leave(addr, size):
        if "end" not in got:
            got["end"] = nds.u32(FIELD)
            got["records"] = [record(nds, s) for s in range(roam.RECORD)]
            got["indices"] = list(nds.read(at + INDICES, roam.RECORD))

    def enter(addr, size):
        if "back" not in got:
            got["here"], got["previous"] = nds.u32(roam.LIVE_ZONE), nds.u32(at + PREVIOUS)
            got["back"] = nds.register("r14") & ~1
            nds.w32(FIELD, seed)
            nds.hook("exec", got["back"], leave)

    nds.hook("exec", AFTER_BATTLE, enter)
    for k in range(END_TRIES):
        if how == "run":
            nds.touch(*RUN_BUTTON)
        else:
            nds.hold("a")
        nds.run(6)
        nds.touch(None)
        nds.hold()
        nds.run(34)
        if "end" in got:
            break
    nds.hook("exec", AFTER_BATTLE, None)
    if "back" in got:
        nds.hook("exec", got["back"], None)
    return got


def after(nds: Nds) -> int:
    nds.load(date.STATES / "grass-jit.dst")
    grass = (nds.u32(date.BLOCK0 + date.ZONE_AT), *date.tile(nds))
    table, here, away = zone_table(nds), 0, 1
    easy, no, yes = (0, 5 * 656), (0, HALF), (HALF, 0x10000)
    first = [easy, easy, yes, (0, HALF)]
    low, high = meet_seed([(29 * 656, 30 * 656)]), meet_seed([(30 * 656, 31 * 656)])
    pair, far = {1: (here, 2), 4: (here, 2)}, {1: (here, 2), 4: (away, 2)}
    # (what, roamers, the step's draws, record HP and status, how it ends, the seed after, the record met)
    cases = [("the first won against, slowed so it does not flee first", pair, first, 1, PARALYSED, "win", 21, 1),
             ("the first left, paralysed", pair, first, ROAMER_HP, PARALYSED, "run", 22, 1),
             ("the only one here left, one elsewhere", far, [easy, easy, yes], ROAMER_HP, 0, "run", 23, 1),
             ("an ordinary one left, the draw 29", pair, [easy, easy, no], ROAMER_HP, 0, "run", low, None),
             ("an ordinary one left, the draw 30", pair, [easy, easy, no], ROAMER_HP, 0, "run", high, None),
             ("an ordinary one left, no roamer anywhere", {}, [easy, easy, no], ROAMER_HP, 0, "run", low, None)]
    failed = 0
    for what, roamers, wants, hp, status, how, seed, which in cases:
        start = met(nds, grass, roamers, 0, meet_seed(wants), hp, status)
        got = ended(nds, how, seed)
        if "end" not in got:
            failed += 1
            print(f"FAILED: {what}: no end: {start} {got}", flush=True)
            continue
        x, want = seed, {}
        jumps = which is not None
        if which is None:
            x = lcg_next(x)
            jumps = (x >> 16) // 656 < 30
        gone = which if how == "win" else None
        for s, (entry, _) in sorted(roamers.items()):
            if s == gone:
                continue
            want[s] = entry
            if jumps and table[entry] == got["here"]:
                while True:
                    x = lcg_next(x)
                    want[s] = (x >> 16) // DIVISOR
                    if table[want[s]] not in (got["previous"], table[entry]):
                        break
        active = {s: got["indices"][s] for s in range(roam.RECORD) if got["records"][s]["active"]}
        ok = {"entries": active == want, "zones": all(got["records"][s]["zone"] == table[k] for s, k in want.items()),
              "draws": got["end"] == x,
              "kept": all((got["records"][s]["hp"], got["records"][s]["status"]) == (hp, status) for s in want)}
        failed += not all(ok.values())
        print(f"{'ok' if all(ok.values()) else 'FAILED'}: {what}: {ok} wants {want} species {start.get('species')} "
              f"previous {got['previous']} entries {got['indices']} "
              f"records {[got['records'][s] for s in roamers]}", flush=True)
    print(f"{failed} failed", flush=True)
    return failed


def caught(nds: Nds) -> int:
    """A Master Ball at the wild Pokémon, then on until the player stands in the field again: every draw of the field's
    generator from the battle's seed on, by its return address, the restores, and what is left in the records."""
    nds.load(date.STATES / "grass-jit.dst")
    grass = (nds.u32(date.BLOCK0 + date.ZONE_AT), *date.tile(nds))
    here, away = 0, 1
    easy, no, yes = (0, 5 * 656), (0, HALF), (HALF, 0x10000)
    cases = [("an ordinary one, no roamer", {}, [easy, easy, no]),
             ("an ordinary one, a roamer elsewhere", {4: (away, 2)}, [easy, easy, no]),
             ("the roamer, another here", {1: (here, 2), 4: (here, 2)}, [easy, easy, yes, (0, HALF)])]
    for what, roamers, wants in cases:
        start = met(nds, grass, roamers, 0, meet_seed(wants), balls=True)
        began, log, back = nds.u32(FIELD), [], []

        def wrote(addr, size):  # the value is the one the write replaces
            log.append((nds.frame, f"{nds.register('r15'):08x} from {nds.register('r14'):08x}", f"{nds.u32(FIELD):08x}"))

        def over(addr, size):
            back.append(nds.frame)
            log.append((nds.frame, "after the battle", f"{nds.u32(FIELD):08x}"))

        nds.hook("write", FIELD, wrote, size=4)
        nds.hook("exec", AFTER_BATTLE, over)
        nds.run(600)  # to the first choice
        for at in (BAG_BUTTON, BALL_POCKET, BALL_AT[MASTER_BALL], USE_BUTTON):
            nds.touch(*at)
            nds.run(8)
            nds.touch(None)
            nds.run(60)
        for _ in range(CATCH_TAPS):
            if back:
                break
            nds.hold("a")  # through the Pokédex page, the nickname and its screen, whose cursor ends on OK
            nds.run(2)
            nds.hold()
            nds.run(30)
        nds.run(300)
        nds.hook("write", FIELD, None, size=4)
        nds.hook("exec", AFTER_BATTLE, None)
        print(f"{what}: met {start.get('species')} ended {bool(back)} party {nds.u32(PARTY - 4)} state as the battle was "
              f"seeded {start.get('state', 0):08x}, at the first look {began:08x}, last {nds.u32(FIELD):08x}", flush=True)
        for frame, who, state in log:
            print(f"  frame {frame} {who} {state}", flush=True)
        for s in roamers:
            print(f"  record {s}: {record(nds, s)}", flush=True)
    return 0


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    parts = {"make": make, "move": move, "meet": meet, "after": after, "caught": caught,
             "ways": lambda n: ways(n, DOOR)}
    return 1 if parts[sys.argv[2]](nds) else 0


if __name__ == "__main__":
    sys.exit(main())
