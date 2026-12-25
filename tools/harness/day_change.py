#!/usr/bin/env python3
"""The daily routine (docs/design/berries.md, The clock), from the house state of script_commands.py: the RTC is set N
days on, and block 0 is copied as the routine (0x02055AC0; r1 = N) starts and as it returns, with the field generator
pinned at its start. Before it, variable 0x403B is 5, 0x403D is MARK, 0x4041 and 0x404E are 0, 0x4050 and 0x405A are MARK, and set are the daily
flags' ends, flags 0x9AB and 0x9AC, the first K of the 20 flags at 0x997 (tier 1 from 8, tier 2 from 12) and the flags
of the people who come back (HOMES, AWAY). CASES: N 1, 3 and 9, each tier, and the zone word (0x1280) written while the
routine runs, for the zones it leaves out. Printed for each: the draws and every changed range of block 0. Checked:
- variable 0x403B falls by N, to 0 at least; 0x4041 is the first draw mod 98 + 2;
- each group record's second number (0x5610 + 0x2C i + 0x28) becomes x 0x6C078965 + 1, N times; the two words at 0x7F24
  become record 1's; variable 0x403C is the high half of record 1's x 0x41C64E6D + 0x3039, and 0x403D is kept;
- the word at 0x7238 is record 1's x 0x5D588B65 + 1;
- 0x404E: a draw mod 100 above the tier's 25, 75 or 90 gives 0xFF, else one more draw mod its 4, 12 or 15; then 0x405A is
  one more draw mod 5. Flags 0x9AB and 0x9AC clear. In zones 457 and 464 none of this, and no draw;
- two draws (& 3) clear the flags of HOMES they pick, but not in the flag's own zone; two more (mod 6) those of AWAY, and
  in zone 256 neither these draws nor a flag. The number of draws in all is as this gives.
About 1 min. usage: run.sh day_change.py ROM
"""
import datetime
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import berry_clock as bc  # noqa: E402
import script_commands as sc  # noqa: E402
from battle_wild import FIELD  # noqa: E402
from nds import DEFAULT_RTC, ROOT, Nds, lcg_draws, lcg_next  # noqa: E402

ROUTINE, BLOCK0, SIZE = 0x02055AC0, 0x0227E1B0, 0xCF2C
VARIABLES, GROUPS, GROUP, GROUP_COUNT, NUMBER = 0x0DAC, 0x5610, 0x2C, 6, 0x28
DAILY_WORDS, SWARM_SEED = 0x7F24, 0x7238
FLAGS = bc.FLAGS - BLOCK0
MARK = 0xBEEF
HOMES, AWAY = (0x30E, 0x30F, 0x310, 0x311), (0x314, 0x315, 0x3B5, 0x3B6, 0x3B7, 0x3B8)
GROUP_STEP = 0x6C078965
HOME_ZONES = (291, 292, 293, 293)
NO_TIER, NO_AWAY, ZONE_AT, HERE = (457, 464), 256, 0x1280, 0
# (days, flags of the 20 set, zone, seed); the seeds' picks reach every flag of HOMES in its zone.
CASES = ((1, 8, HERE, 0x13579BDF), (3, 0, HERE, 0x1), (9, 12, HERE, 0x2), (1, 7, HERE, 0x3), (1, 11, HERE, 0x4),
         (1, 0, HERE, 0x5), (1, 0, HERE, 0x6), (1, 20, HERE, 0x7), (1, 8, 457, 0x8), (1, 8, 464, 0x9),
         (1, 8, 291, None), (1, 8, 292, None), (1, 8, 293, None), (1, 8, 256, 0xA))
COUNTDOWN, LOW, HIGH, DAILY, HIDDEN, KEPT, FIFTH = 0x403B, 0x403C, 0x403D, 0x4041, 0x404E, 0x4050, 0x405A
MASK = 0xFFFFFFFF
TIERED_FROM, TIERED, CLEARED = 0x997, 20, (0x9AB, 0x9AC)
# What the checks cover, (offset, bytes): the variables, the flags, the groups' numbers, the words, and section 12's
# seed at 0x3CF4 with its slots, empty in this state (the Underground's, not checked).
KNOWN = ((0x0E22, 6), (0x0E2E, 2), (0x0E48, 2), (0x0E60, 2), (0x0FEC, 0x16C), *((0x5638 + 0x2C * i, 4) for i in range(6)),
         (0x7238, 4), (0x7F24, 8), (0x3CF4, 4))
TIER_CHANCE, TIER_KINDS = (25, 75, 90), (4, 12, 15)


def variable(b: bytes, v: int) -> int:
    return struct.unpack_from("<H", b, VARIABLES + 2 * (v - 0x4000))[0]


def u32(b: bytes, at: int) -> int:
    return struct.unpack_from("<I", b, at)[0]


def ranges(a: bytes, b: bytes) -> list[tuple[int, int]]:
    out: list[tuple[int, int]] = []
    for i in range(len(a)):
        if a[i] != b[i]:
            if out and i - out[-1][1] <= 4:
                out[-1] = (out[-1][0], i + 1)
            else:
                out.append((i, i + 1))
    return out


def clear_flag(nds: Nds, f: int) -> None:
    b = nds.read(bc.FLAGS + f // 8, 1)[0]
    nds.write(bc.FLAGS + f // 8, bytes([b & ~(1 << f % 8)]))


def ruled(seed: int, count: int, zone: int) -> dict:
    """0x4041, 0x404E (none: not written), the flags of HOMES and AWAY cleared, and the draws, by the rule."""
    state, used = seed, 0

    def draw() -> int:
        nonlocal state, used
        state, used = lcg_next(state), used + 1
        return state >> 16

    out: dict = {"daily": draw() % 98 + 2, "hidden": None, "fifth": None, "picked": []}
    if zone not in NO_TIER:
        tier = 2 if count >= 12 else 1 if count >= 8 else 0
        out["hidden"] = 0xFF if draw() % 100 > TIER_CHANCE[tier] else draw() % TIER_KINDS[tier]
        out["fifth"] = draw() % 5
    out["picked"] = [draw() & 3, draw() & 3]
    clear = {HOMES[i] for i in out["picked"] if HOME_ZONES[i] != zone}
    if zone != NO_AWAY:
        clear |= {AWAY[draw() % 6], AWAY[draw() % 6]}
    return out | {"clear": clear, "draws": used}


def seed_for(zone: int, count: int) -> int:
    """A seed whose two HOMES picks are both of `zone`."""
    return next(s for s in range(1, 1 << 16) if all(HOME_ZONES[i] == zone for i in ruled(s, count, zone)["picked"]))


def ran(nds: Nds, days: int, count: int, zone: int, seed: int) -> dict:
    nds.load(str(sc.HOUSE))
    fixed = datetime.datetime(*DEFAULT_RTC)
    nds.lib.desmume_harness_fix_rtc(*DEFAULT_RTC[:6])
    bc.write(nds, datetime.datetime(2099, 1, 1))
    nds.run(4)
    base = BLOCK0 + VARIABLES
    for v, value in ((COUNTDOWN, 5), (HIGH, MARK), (DAILY, 0), (HIDDEN, 0), (KEPT, MARK), (FIFTH, MARK)):
        nds.write(base + 2 * (v - 0x4000), struct.pack("<H", value))
    for i in range(TIERED):
        clear_flag(nds, TIERED_FROM + i)
    for f in (bc.DAILY_FIRST, bc.DAILY_LAST, bc.DAILY_LAST + 1, *range(TIERED_FROM, TIERED_FROM + count), *CLEARED,
              *HOMES, *AWAY):
        bc.set_flag(nds, f)
    log: dict = {}

    def leave(addr, size):
        if "after" not in log:
            log["after"], log["end"] = nds.read(BLOCK0, SIZE), nds.u32(FIELD)
            nds.w32(BLOCK0 + ZONE_AT, log["zone"])

    def enter(addr, size):
        if "before" in log:
            return
        log["days"] = nds.register("r1")
        nds.w32(FIELD, seed)
        log["zone"] = nds.u32(BLOCK0 + ZONE_AT)
        if zone != HERE:
            nds.w32(BLOCK0 + ZONE_AT, zone)
        log["before"] = nds.read(BLOCK0, SIZE)
        log["back"] = nds.register("r14") & ~1
        nds.hook("exec", log["back"], leave)

    nds.hook("exec", ROUTINE, enter)
    t = fixed + datetime.timedelta(days=days)
    nds.lib.desmume_harness_fix_rtc(t.year, t.month, t.day, t.hour, t.minute, t.second)
    nds.run(60)
    nds.hook("exec", ROUTINE, None)
    if "back" in log:
        nds.hook("exec", log["back"], None)
    return log


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name: str, ok: bool, got: object) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok' if ok else 'FAILED'}: {name}" + ("" if ok else f": {got}"), flush=True)

    for days, count, zone, given in CASES:
        seed = given if given is not None else seed_for(zone, count)
        log = ran(nds, days, count, zone, seed)
        print(f"-- N {days}, {count} of the 20 flags, zone {zone or 'the house'}, seed {seed:#x}", flush=True)
        check("the routine runs with N", log.get("days") == days and "after" in log, log.get("days"))
        if "after" not in log:
            continue
        a, b = log["before"], log["after"]
        print(f"  draws {lcg_draws(seed, log['end'], 50)}; changed " +
              " ".join(f"{s:#x}-{e:#x}:{a[s:e].hex()[:24]}>{b[s:e].hex()[:24]}" for s, e in ranges(a, b)[:40]), flush=True)
        want = ruled(seed, count, zone)
        check("0x403B falls by N", variable(b, COUNTDOWN) == max(0, 5 - days), variable(b, COUNTDOWN))
        check("0x4041 is the first draw mod 98 + 2", variable(b, DAILY) == want["daily"], variable(b, DAILY))
        stepped = []
        for i in range(GROUP_COUNT):
            v = u32(a, GROUPS + GROUP * i + NUMBER)
            for _ in range(days):
                v = (v * GROUP_STEP + 1) & MASK
            stepped.append(v)
        got = [u32(b, GROUPS + GROUP * i + NUMBER) for i in range(GROUP_COUNT)]
        check("the groups' second numbers are stepped N times", got == stepped, (got, stepped))
        words = [u32(b, DAILY_WORDS + 4 * i) for i in range(4)]
        check("0x7F24 is record 1's number", words[0] == got[1], ([hex(w) for w in words], hex(got[1])))
        lottery = (got[1] * 0x41C64E6D + 0x3039) & MASK
        check("0x403C is its next number's high half, 0x403D kept",
              (variable(b, LOW), variable(b, HIGH)) == (lottery >> 16, MARK),
              (hex(variable(b, LOW)), hex(variable(b, HIGH)), hex(lottery)))
        swarm = (got[1] * 0x5D588B65 + 1) & MASK
        check("0x7238 is record 1's x 0x5D588B65 + 1", u32(b, SWARM_SEED) == swarm, hex(u32(b, SWARM_SEED)))
        check("0x7F28 is record 1's number too", words[1] == got[1], hex(words[1]))
        hidden = want["hidden"] if want["hidden"] is not None else 0
        check("0x404E by the tier", variable(b, HIDDEN) == hidden, (variable(b, HIDDEN), hidden))
        fifth = want["fifth"] if want["fifth"] is not None else MARK
        check("0x405A is the next draw mod 5", variable(b, FIFTH) == fifth, (variable(b, FIFTH), fifth))
        cleared = {f for f in HOMES + AWAY + CLEARED if not b[FLAGS + f // 8] >> f % 8 & 1}
        expected = want["clear"] | (set(CLEARED) if want["hidden"] is not None else set())
        check("the flags cleared are the draws'", cleared == expected,
              (sorted(map(hex, cleared)), sorted(map(hex, expected))))
        rest = [(hex(s), hex(e)) for s, e in ranges(a, b) if not any(s < k + n and k < e for k, n in KNOWN)]
        check("nothing else in block 0 changes", not rest, rest)
        used = lcg_draws(seed, log["end"], 50)
        check(f"{want['draws']} draws", used == want["draws"], used)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
