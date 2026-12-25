"""The wild meeting's general check by the date and the ground (encounters.md, The general check), from the house state
of script_commands.py: as script_surf_encounters.py, the test-bed script gives Turtwig and warps the player beside
the tile, on water (Route 218, surfing), on grass (the tile grass-jit.dst stands on, on foot or with `200 1` on the
bike) and in deep grass (behaviour 3, zone 407); each state is kept (Nds.checkpoint).
The table read from RAM, overlay 6: 12 rows at 0x0224954C (a count, a pointer to u16 entries: the day in the high
byte, an index in the low byte) and the signed words at 0x02249538. Days taken from it: 1 January, one listed day for
each index, and the first day of the year it does not list.
Each trial loads a state, sets the RTC to noon of the day and lets the field's tick store it, sets the step counter
(0x0229F9F0) to 8, past every first-steps gate, and takes one step right with the field generator pinned as the
encounter check (0x021D249C) starts. The rule: 40, + 30 in deep grass or on the bike, + the day's change, which is left
out while the minutes at block 0 + 0x44, set when the console's clock was changed, are not 0. Checked, for each case: a first draw in the bucket (value / 656) just
below the rule's number starts a battle and one in that bucket does not, the next two buckets below 5 in both.
Prints numbers only. About 4 min. usage: run.sh encounter_date.py ROM
"""
import datetime
import random
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import berry_clock as bc  # noqa: E402
import script_commands as sc  # noqa: E402
import script_surf_encounters as surf  # noqa: E402
from battle_force import BATTLE_RNG, STATES, tile  # noqa: E402
from battle_wild import FIELD, SEED_LR, STEPS  # noqa: E402
from nds import DEFAULT_RTC, ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

ROWS, CHANGES, INDICES = 0x0224954C, 0x02249538, 5
BLOCK0, PENALTY, ZONE_AT = 0x0227E1B0, 0x44, 0x1280
PAST_GATE, EASY = 8, 5
GENERAL, MORE = 40, 30
DEEP = (407, 821, 418)  # one tile left of deep grass (field_bike_tiles.py)
YEAR = 2026
ON_BIKE = bytes([0xC8, 0x00, 0x01])  # 200 and its byte


def table(nds: Nds) -> dict[tuple[int, int], int]:
    out = {}
    for month in range(12):
        count, at = struct.unpack("<II", nds.read(ROWS + 8 * month, 8))
        for i in range(count):
            entry = nds.u16(at + 2 * i)
            out[month + 1, entry >> 8] = entry & 0xFF
    return out


def beside(zone: int, x: int, z: int, bike: bool):
    def make(nds: Nds) -> None:
        nds.load(str(sc.HOUSE))
        sc.keys(nds, sc.TO_HER)
        script = words(150, 387, 5, 0, 0x800D) + words(190, zone, 0, x, z, 3) + (ON_BIKE if bike else b"") + words(2)
        nds.hook("exec", sc.handler(nds, 73),
                 lambda a, s: nds.write(nds.u32(nds.register("r0") + 8) + 2, script))
        nds.hold("a")
        nds.run(4)
        nds.hold()
        nds.run(400)
        nds.hook("exec", sc.handler(nds, 73), None)
    return make


def reach(nds: Nds, ground: str, grass: tuple[int, int, int]) -> None:
    if ground == "water":
        nds.checkpoint("surf-218", surf.surfed, sc.HOUSE, surf.ZONE, surf.BANK)
        return
    place, bike = (DEEP if ground == "deep" else grass), ground == "bike"
    nds.checkpoint(f"wild-{ground}", beside(*place, bike), sc.HOUSE, *place, bike)


def seed_with(first: int, rnd: random.Random) -> int:
    while True:
        seed = rnd.getrandbits(32)
        a, b, c = surf.buckets(seed, 3)
        if a == first and b < EASY and c < EASY:
            return seed


def trial(nds: Nds, ground: str, grass, day: tuple[int, int], penalty: int, seed: int) -> dict:
    reach(nds, ground, grass)
    nds.lib.desmume_harness_fix_rtc(*DEFAULT_RTC[:6])
    bc.write(nds, datetime.datetime(2099, 1, 1))
    nds.run(4)
    nds.lib.desmume_harness_fix_rtc(YEAR, *day, 12, 0, 0)
    nds.run(60)
    nds.w32(BLOCK0 + PENALTY, penalty)
    nds.write(STEPS, bytes([PAST_GATE]))
    got = {"date": bc.record(nds)[2:4], "pinned": 0, "met": False}
    record = sc.PLAYER_RECORD
    got["from"] = (nds.u32(record + 0x58), nds.u32(record + 0x60))

    def pin(addr, size):
        if not got["pinned"]:
            got["pinned"] = 1
            got["penalty"] = nds.u32(BLOCK0 + PENALTY)
            nds.w32(FIELD, seed)

    def seeded(addr, size):
        got["met"] |= nds.register("r14") == SEED_LR

    nds.hook("exec", surf.CHECK, pin)
    nds.hook("write", BATTLE_RNG, seeded, size=4)
    nds.hold("right")
    nds.run(surf.TAP)
    nds.hold()
    for _ in range(300):
        nds.run(1)
        if got["met"]:
            break
    nds.hook("exec", surf.CHECK, None)
    nds.hook("write", BATTLE_RNG, None, size=4)
    got["to"] = (nds.u32(record + 0x58), nds.u32(record + 0x60))
    return got


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(STATES / "grass-jit.dst")
    grass = (nds.u32(BLOCK0 + ZONE_AT), *tile(nds))
    print(f"grass: zone {grass[0]} tile {grass[1:]}", flush=True)
    reach(nds, "water", grass)
    listed = table(nds)
    changes = struct.unpack(f"<{INDICES}i", nds.read(CHANGES, 4 * INDICES))
    print(f"{len(listed)} days listed, changes {changes}, indices {sorted(set(listed.values()))}", flush=True)
    new_year = (1, 1)
    days = [new_year]
    for index in sorted(set(listed.values())):
        days.append(next(d for d, i in sorted(listed.items()) if i == index and d != new_year))
    day = datetime.date(YEAR, 1, 1)
    while (day.month, day.day) in listed:
        day += datetime.timedelta(days=1)
    plain = (day.month, day.day)
    cases = [("water", d, 0) for d in (*days, plain)] + [("water", new_year, 100)]
    cases += [(g, d, 0) for g in ("grass", "bike", "deep") for d in (new_year, plain)]
    rnd, failed = random.Random(0x276), 0
    for ground, d, penalty in cases:
        change = 0 if penalty else changes[listed[d]] if d in listed else 0
        rule = GENERAL + (MORE if ground in ("bike", "deep") else 0) + change
        for first in (rule - 1, rule):
            got = trial(nds, ground, grass, d, penalty, seed_with(first, rnd))
            ok = got["pinned"] and got["date"] == d and got["met"] == (first < rule)
            failed += not ok
            print(f"{'ok' if ok else 'FAILED'}: {ground} {d} index {listed.get(d)} penalty {penalty} rule {rule} "
                  f"bucket {first}: {got}", flush=True)
    print(f"{failed} failed", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
