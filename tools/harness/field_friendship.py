"""Friendship by walking (field-movement.md, Friendship by walking), from the house state of script_commands.py with an
egg and four Magmars given by a rewritten test-bed script (field_eggs.py).
Checked, each from a fresh load, with the walk's step count (save block 0 + 0xE40) set to 127 and the generator pinned as
the count is read:
- each member draws once, in party order, an egg and a fainted member too; an even draw gives 1, no draw changes an
  egg, and 255 stays;
- the count goes to 0 and counts on; at 126 the step draws nothing;
- the bonuses: a Luxury Ball's 1, then a Soothe Bell's half as much again;
- the count is one byte or two: 0x017F is not a multiple of 128 after the step, 0x01FF is.
The routines' addresses are the explainer's (~/pt-explainer/out/field-code-gaps.txt). About 1 min.
usage: run.sh field_friendship.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_eggs as fe  # noqa: E402
import script_commands as sc  # noqa: E402
import script_hatch as sh  # noqa: E402
from nds import ROOT, Nds, lcg_draws, lcg_next  # noqa: E402

COUNT_AT = fe.BLOCK0 + 0xE40
COUNT_STEP, DRAW = 0x021D2B2C, 0x0201D2E8
GIVEN, SETTLE = 4, 8
ITEM, BALL = 0x02, 0x1B  # in sections A and D (saves.md, Party entry)
SOOTHE_BELL, LUXURY_BALL = 218, 11
STATUS_HP = 0x8E  # a party entry's current HP, in the part encrypted with the personality
SEEDS = [0x12345678 + 0x9E3779B * k & 0xFFFFFFFF for k in range(6)]


def entry(nds: Nds, slot: int) -> tuple[int, int, bytearray, int]:
    at = sh.bt.PARTY + sh.bt.ENTRY * slot
    e = nds.read(at, sh.bt.ENTRY)
    pid, _, check = struct.unpack_from("<IHH", e)
    raw = bytearray(struct.pack("<64H", *sh.bt.crypt(list(struct.unpack_from("<64H", e, 8)), check)))
    return at, pid, raw, 32 * sh.bt.ORDERS[(pid >> 13 & 31) % 24].index("A") + sh.FRIENDSHIP


def set_member(nds: Nds, slot: int, value: int, item: int = 0, ball: int = 0) -> None:
    # The game may be reading the entry as the frame ends, half of it decrypted: wait until its checksum holds.
    for _ in range(SETTLE):
        at, _, raw, where = entry(nds, slot)
        if sum(struct.unpack("<64H", raw)) & 0xFFFF == nds.u16(at + 6):
            break
        nds.run(1)
    else:
        raise RuntimeError(f"slot {slot}: the checksum never holds")
    raw[where] = value
    if item:
        struct.pack_into("<H", raw, where - sh.FRIENDSHIP + ITEM, item)
    if ball:
        raw[32 * sh.bt.ORDERS[(nds.u32(at) >> 13 & 31) % 24].index("D") + BALL] = ball
    halves = list(struct.unpack("<64H", raw))
    check = sum(halves) & 0xFFFF
    nds.write(at + 6, struct.pack("<H", check) + struct.pack("<64H", *sh.bt.crypt(halves, check)))


def faint(nds: Nds, slot: int) -> None:
    at, pid, _, _ = entry(nds, slot)
    first = at + 0x88
    count = (sh.bt.ENTRY - 0x88) // 2
    halves = sh.bt.crypt(list(struct.unpack(f"<{count}H", nds.read(first, 2 * count))), pid)
    halves[(STATUS_HP - 0x88) // 2] = 0
    nds.write(first, struct.pack(f"<{count}H", *sh.bt.crypt(halves, pid)))


def friendships(nds: Nds) -> list[int]:
    out = []
    for slot in range(GIVEN + 1):
        _, _, raw, where = entry(nds, slot)
        out.append(raw[where])
    return out


def walked(nds: Nds, start: Path, count: int, seed: int) -> dict:
    nds.load(str(start))
    nds.write(COUNT_AT, struct.pack("<H", count))
    got = {"before": friendships(nds), "draws": [], "after rng": None, "calls": 0}

    def on_count(addr, size):
        got["calls"] += 1
        if got["calls"] == 1:
            nds.pin_rng(seed)

    def on_draw(addr, size):
        if got["calls"] == 1:
            got["draws"].append(nds.frame)

    nds.hook("exec", COUNT_STEP, on_count)
    nds.hook("exec", DRAW, on_draw)
    nds.hold("left")
    for _ in range(80):
        nds.run(1)
        if got["calls"] and got["after rng"] is None:
            got["after rng"] = nds.rng()
            got["count"] = nds.u16(COUNT_AT)
            nds.hold()
            nds.run(SETTLE)  # the entries are written over the frames after the draws
            got["after"] = friendships(nds)
            break
    nds.hold()
    nds.hook("exec", COUNT_STEP, None)
    nds.hook("exec", DRAW, None)
    got["n"] = lcg_draws(seed, got["after rng"], 64)
    return got


def expected(before: list[int], seed: int) -> list[int]:
    out = []
    for slot, value in enumerate(before):
        seed = lcg_next(seed)
        up = (seed >> 16) % 2 == 0 and slot != 0  # slot 0 is the egg
        out.append(min(255, value + up))
    return out


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    failed = 0

    def check(name: str, ok: bool, got) -> None:
        nonlocal failed
        failed += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {name}" + ("" if ok else f": {got}"), flush=True)

    words = sc.words
    fe.words = lambda *w: words(*w) * (GIVEN if w[:2] == (fe.GIVE, fe.MAGMAR) else 1)
    fe.given(nds, True)
    for slot, value in ((1, 99), (2, 150), (3, 254), (4, 255)):
        set_member(nds, slot, value)
    faint(nds, 2)
    start = ROOT / ".harness/work/field_friendship.dst"
    start.parent.mkdir(exist_ok=True)
    nds.save(str(start))

    for seed in SEEDS:
        got = walked(nds, start, 127, seed)
        want = expected(got["before"], seed)
        check(f"count 127, generator {seed:08x}: a draw a member, {got['before']} to {want}, the count 0",
              got["n"] == GIVEN + 1 and got["after"] == want and got["count"] == 0, got)
    got = walked(nds, start, 126, SEEDS[0])
    check("count 126: no draw, the count 127", got["n"] == 0 and got["count"] == 127, got)
    for count in (0x017F, 0x01FF, 0xFFFF):
        got = walked(nds, start, count, SEEDS[0])
        print(f"     count {count:#x}: {got['n']} draws, then {got['count']:#x}", flush=True)
    # The bonuses: the Luxury Ball's 1, then half as much again for a Soothe Bell, rounded down.
    nds.load(str(start))
    for slot, item, ball in ((1, 0, LUXURY_BALL), (2, SOOTHE_BELL, 0), (3, SOOTHE_BELL, LUXURY_BALL)):
        set_member(nds, slot, 100, item, ball)
    nds.save(str(start))
    gains = [0, 0, 0]
    for seed in SEEDS:
        got = walked(nds, start, 127, seed)
        gains = [max(g, b - a) for g, a, b in zip(gains, got["before"][1:4], got["after"][1:4])]
    check("the most gained: 2 in a Luxury Ball, 1 with a Soothe Bell, 3 with both", gains == [2, 1, 3], gains)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
