"""People who look round and wander by themselves (field-movement.md, People who move by themselves), in the grass state
and seven more zones, with the player standing still. Each person's next draw is predicted from their code and their
last wait, over 1,200 frames:
- a person draws on those frames only, and those who draw on one frame do it in the order of their records;
- a wait is the list's entry draw % 4 (16, 32, 48, 64 field updates, of two frames); a way is the code's entry draw % n;
- the facing is the way drawn; a wanderer steps one tile that way, or stays when that leaves its range.
Then twelve people who patrol, each tile against the rule (`patrols`), and two who spin. Then beside a trainer who
patrols (code 0x14), and by someone to talk to:
- both tiles of a person's step stop the player; A talks to them only on the tile they walk to, and they end the step
  before they turn;
- everyone else stops where they are, mid-step too, until the talk ends, and does not make it longer.
The codes and routines are the explainer's (~/pt-explainer/out/people-own-movement.txt). About 4 min.
usage: run.sh field_own_movement.py ROM [FRAMES]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
from check_encounters import ZONE_SIZE, ZONE_TABLE  # noqa: E402
from field_people import FIRST, MOST, SIZE, STATE  # noqa: E402
from nds import ROOT, Nds, lcg_next  # noqa: E402
import script_warp as sw  # noqa: E402

UP, DOWN, LEFT, RIGHT = range(4)
WAITS = (16, 32, 48, 64)
LOOKS = {2: (UP, DOWN, LEFT, RIGHT), 6: (UP, LEFT), 7: (UP, RIGHT), 8: (DOWN, LEFT), 9: (DOWN, RIGHT),
         0xA: (UP, DOWN, LEFT), 0xB: (UP, DOWN, RIGHT), 0xC: (UP, LEFT, RIGHT), 0xD: (DOWN, LEFT, RIGHT),
         0x2D: (UP, DOWN), 0x2E: (LEFT, RIGHT)}
WANDERS = {3: (UP, DOWN, LEFT, RIGHT), 4: (UP, DOWN), 5: (LEFT, RIGHT)}
STEPS = {UP: (0, -1), DOWN: (0, 1), LEFT: (-1, 0), RIGHT: (1, 0)}
ZONES, EVENTS, LOADED = 593, 0x10, 60
GRASS, BY_SOMEONE = 342, (112, 854)
PATROL, BESIDE = 336, (301, 630)    # the event file of a code 0x14 trainer, and a tile beside their way
# Event file, code and home of the patrollers followed, with the player ASIDE tiles up and left of home.
PATROLS = ((336, 0x14, 299, 631), (447, 0x18, 855, 636), (386, 0x1C, 612, 397), (340, 0x25, 405, 714),
           (369, 0x26, 342, 385), (333, 0x27, 207, 598), (281, 0x28, 4, 5), (77, 0x29, 13, 10), (77, 0x2A, 16, 7),
           (449, 0x2A, 731, 440), (240, 0x2B, 33, 44), (333, 0x2C, 206, 625))
ASIDE = 3
SPINNERS, SPIN = ((333, 0x12, 215, 633), (357, 0x13, 520, 848)), 46
SPINS = {0x12: (UP, LEFT, DOWN, RIGHT), 0x13: (UP, RIGHT, DOWN, LEFT)}
ROUNDS = {0x18: (LEFT, DOWN, UP, RIGHT), 0x1C: (DOWN, UP, LEFT, RIGHT), 0x25: (LEFT, DOWN, RIGHT, UP),
          0x26: (RIGHT, UP, LEFT, DOWN), 0x27: (LEFT, DOWN, RIGHT, UP), 0x28: (RIGHT, UP, LEFT, DOWN),
          0x29: (RIGHT, DOWN, LEFT, UP), 0x2A: (LEFT, UP, RIGHT, DOWN), 0x2B: (LEFT, UP, RIGHT, DOWN),
          0x2C: (DOWN, LEFT, UP, RIGHT)}
KEY_READ, STEP = 3, 20          # frames from a press to the player's step, and more than a step and a turn
UPDATE = 2                      # frames
WALKED, STOOD = 9, 2            # updates from a wanderer's way to its next wait: after a step, and in place
CODE, FACING, HOME, RANGE, TILE = 0x14, 0x28, (0x4C, 0x54), (0x44, 0x48), (0x58, 0x60)
GOAL, POSITION = (0x64, 0x6C), 0x70
STEPPING, HELD = 0x2, 0x40    # the record's status bits
WORK, WALKING = 0xD8, 4          # the code's own state: 2 waiting, 4 walking
WAIT, WAY = 0x0206530C, 0x02065330


class Person:
    def __init__(self, nds: Nds, k: int):
        self.nds, self.k, self.at = nds, k, FIRST + SIZE * k
        self.code = nds.u32(self.at + CODE)
        self.due: tuple[int, str] | None = None     # (frame, the draw); none until a first draw places the person
        self.goal: tuple[int, int] | None = None
        self.home, self.range = [self.signed(a) for a in HOME], [self.signed(a) for a in RANGE]

    def signed(self, at: int) -> int:
        return int.from_bytes(self.nds.read(self.at + at, 4), "little", signed=True)

    def tile(self) -> tuple[int, int]:
        return self.nds.u32(self.at + TILE[0]), self.nds.u32(self.at + TILE[1])


def check(nds: Nds, name: str, frames: int) -> int:
    people = {k: Person(nds, k) for k in range(1, MOST) if nds.u32(FIRST + SIZE * k) & 1
              and nds.u32(FIRST + SIZE * k + CODE) in LOOKS | WANDERS}
    calls: list[tuple[str, int, int]] = []

    def drawn(kind: str):
        # r5 is the person whose routine draws; the draw is the generator's next.
        return lambda a, s: calls.append((kind, (nds.register("r5") - FIRST) // SIZE, lcg_next(nds.rng()) >> 16))

    nds.hook("exec", WAIT, drawn("wait"))
    nds.hook("exec", WAY, drawn("way"))
    waits = steps = stays = blocked = 0
    wrong: list[str] = []
    codes: dict[int, int] = {}
    walls: list[str] = []
    for f in range(1, frames + 1):
        before = {k: p.tile() for k, p in people.items()}
        nds.run(1)
        got, calls[:] = list(calls), []
        if [k for _, k, _ in got] != sorted(k for _, k, _ in got):
            wrong.append(f"{f}: drawn out of the records' order: {got}")
        drew: dict[int, list[tuple[str, int]]] = {}
        for kind, k, value in got:
            drew.setdefault(k, []).append((kind, value))
        for k, p in people.items():
            mine = drew.pop(k, [])
            kinds = [kind for kind, _ in mine]
            want = [] if p.due is None or p.due[0] != f else ["wait", "way"] if p.code in LOOKS else [p.due[1]]
            if p.due is not None and kinds != want:
                wrong.append(f"{f}: person {k} drew {kinds}, not {want}")
                p.due = None
                continue
            for kind, value in mine:
                if kind == "wait":
                    if p.goal is not None and p.tile() != p.goal:
                        wrong.append(f"{f}: person {k} is at {p.tile()}, not {p.goal}")
                    wait = WAITS[value % len(WAITS)]
                    waits += 1
                    p.due = (f + UPDATE * wait, "wait") if p.code in LOOKS else (f + UPDATE * (wait - 1), "way")
                    continue
                ways = (LOOKS | WANDERS)[p.code]
                way = ways[value % len(ways)]
                codes[p.code] = codes.get(p.code, 0) + 1
                if nds.u32(p.at + FACING) != way:
                    wrong.append(f"{f}: person {k} faces {nds.u32(p.at + FACING)}, not {way}")
                if p.code in LOOKS:
                    continue
                going = nds.u8(p.at + WORK) == WALKING
                ahead = tuple(v + d for v, d in zip(before[k], STEPS[way]))
                within = all(r < 0 or abs(v - h) <= r for v, h, r in zip(ahead, p.home, p.range))
                steps, stays = steps + going, stays + (not going)
                if going and not within:
                    wrong.append(f"{f}: person {k} walks to {ahead}, past range {p.range} of {p.home}")
                if not going and within:
                    blocked += 1
                    walls.append(f"person {k} by {ahead}")
                p.goal = ahead if going else before[k]
                p.due = (f + UPDATE * (WALKED if going else STOOD), "wait")
        if drew:
            wrong.append(f"{f}: others drew: {drew}")
    nds.hook("exec", WAIT, None)
    nds.hook("exec", WAY, None)
    counts = ", ".join(f"{c:#x}: {n}" for c, n in sorted(codes.items()))
    print(f"{'FAIL' if wrong else 'ok  '} {name}: {frames} frames, {len(people)} people, {waits} waits; ways by code "
          f"{counts}; {steps} steps, {stays} stays, {blocked} of them inside the range {sorted(set(walls))}"
          + "".join("\n     " + w for w in wrong[:8]), flush=True)
    return 1 if wrong else 0


# Zones with the codes the grass state has none of, by event file, and the tile the player is put on: near the middle of
# the map, away from every trainer's sight. Between them codes 4, 6-8, 0xA, 0xB, 0xD, 0x2D and 0x2E.
PLACES = ((302, 21, 22), (333, 204, 622), (331, 160, 715), (45, 3, 3), (359, 660, 820), (2, 170, 765), (312, 10, 14))


def tiles(nds: Nds, k: int) -> tuple[tuple[int, int], tuple[int, int], bool, bool]:
    """The tile person k leaves (or stands on), the one they walk to, whether they are mid-step and whether held."""
    at = FIRST + SIZE * k
    return ((nds.u32(at + TILE[0]), nds.u32(at + TILE[1])), (nds.u32(at + GOAL[0]), nds.u32(at + GOAL[1])),
            bool(nds.u32(at) & STEPPING), bool(nds.u32(at) & HELD))


def meets(nds: Nds) -> int:
    """A patroller passing the player's tile side on: when the player can step into their row, and when A talks."""
    zone = next(k for k in range(ZONES) if nds.u16(ZONE_TABLE + ZONE_SIZE * k + EVENTS) == PATROL)
    x, z = BESIDE
    sw.warped(nds, zone, x, z, DOWN)
    nds.run(2)
    who = next(k for k in range(1, MOST) if nds.u32(FIRST + SIZE * k) & 1 and nds.u32(FIRST + SIZE * k + CODE) == 0x14)
    start = ROOT / ".harness/work/field_own_movement.dst"
    start.parent.mkdir(parents=True, exist_ok=True)
    nds.save(str(start))
    wrong, seen = [], set()
    for wait in range(0, 72, 3):
        nds.load(str(start))
        nds.run(wait)
        first = tiles(nds, who)[:2]
        nds.hold("down")
        nds.run(KEY_READ)
        old, new, _, _ = tiles(nds, who)
        nds.hold()
        if first != (old, new):
            continue            # their tiles changed around the press: which it met is not known
        walked = tiles(nds, 0)[1] != (x, z)
        on_old, on_new = old == (x, z + 1), new == (x, z + 1)
        if walked == (on_old or on_new):
            wrong.append(f"walk at {wait}: they go from {old} to {new}, the player {'walks' if walked else 'stays'}")
        nds.load(str(start))
        nds.run(wait)
        nds.hold("a")
        nds.run(KEY_READ + 1)
        old, new, stepping, _ = tiles(nds, who)
        nds.hold()
        talks = tiles(nds, 0)[3]
        if talks != (new == (x, z + 1)):
            wrong.append(f"A at {wait}: they go from {old} to {new}, {'a' if talks else 'no'} talk")
        seen |= {("walk", walked, on_old, on_new), ("talk", talks, old == (x, z + 1), new == (x, z + 1))}
        if talks and stepping:
            nds.run(STEP)
            old, new, stepping, held = tiles(nds, who)
            if stepping or not held or old != new or nds.u32(FIRST + SIZE * who + FACING) != UP:
                wrong.append(f"A at {wait}: the one talked to did not end the step and turn")
    wanted = {("walk", True, False, False), ("walk", False, True, False), ("walk", False, False, True),
              ("talk", False, True, False), ("talk", True, False, True)}
    if not wanted <= seen:
        wrong.append(f"cases not met: {wanted - seen} of {seen}")
    print(f"{'FAIL' if wrong else 'ok  '} zone {zone}: a patroller's tiles: {len(seen)} cases seen"
          + "".join("\n     " + w for w in wrong[:8]), flush=True)
    return 1 if wrong else 0


def talks(nds: Nds) -> int:
    """A talk while others are mid-step: they stop where they are, and the talk is as long as with everyone still."""
    sw.warped(nds, GRASS, *BY_SOMEONE, DOWN)
    nds.run(20)
    start = ROOT / ".harness/work/field_own_movement.dst"
    nds.save(str(start))
    wrong, ends, frozen = [], set(), 0
    for wait in (1, 9, 15, 61):
        nds.load(str(start))
        nds.run(wait)
        nds.hold("a")
        nds.run(4)
        nds.hold()
        held = [k for k in range(1, MOST) if nds.u32(FIRST + SIZE * k) & 1]
        mid = [k for k in held if tiles(nds, k)[2]]
        frozen += len(mid)
        before = [nds.read(FIRST + SIZE * k + POSITION, 12) for k in mid]
        nds.run(100)
        after = [nds.read(FIRST + SIZE * k + POSITION, 12) for k in mid]
        if not all(tiles(nds, k)[3] for k in held) or before != after:
            wrong.append(f"at {wait}: someone went on")
        frames = 104
        while tiles(nds, 0)[3] and frames < 1000:
            nds.hold("a") if frames % 8 == 0 else nds.hold() if frames % 8 == 4 else None
            nds.run(1)
            frames += 1
        nds.hold()
        ends.add(frames)
        nds.run(STEP)
        if any(tiles(nds, k)[3] for k in held):
            wrong.append(f"at {wait}: someone is still held after the talk")
    if len(ends) != 1 or not frozen:
        wrong.append(f"the talks end after {ends} frames, with {frozen} people stopped mid-step")
    print(f"{'FAIL' if wrong else 'ok  '} a talk of {ends} frames, {frozen} people stopped mid-step"
          + "".join("\n     " + w for w in wrong[:8]), flush=True)
    return 1 if wrong else 0


def patrols(nds: Nds) -> int:
    """Patrollers over 700 frames: the tiles they walk to, a tile every 16 frames, against the rule: on to the code's
    next way when the next tile leaves the range, or when they are back on home's column (a way left or right) or
    row."""
    bad = 0
    for file, code, x, z in PATROLS:
        zone = next(k for k in range(ZONES) if nds.u16(ZONE_TABLE + ZONE_SIZE * k + EVENTS) == file)
        sw.warped(nds, zone, x - ASIDE, z - ASIDE, DOWN)
        k = next(k for k in range(1, MOST) if nds.u32(FIRST + SIZE * k) & 1 and nds.u32(FIRST + SIZE * k + CODE) == code
                 and nds.u32(FIRST + SIZE * k + HOME[0]) == x)
        p = Person(nds, k)
        ways = ROUNDS.get(code)
        walked, last = [], None
        for f in range(1, 701):
            nds.run(1)
            now = tiles(nds, k)[1]
            if now != last:
                walked.append((f, now))
                last = now
        # The way of the first step seen gives the leg; from there the rule gives every tile.
        steps = {v: way for way, v in STEPS.items()}
        way = steps[(walked[1][1][0] - walked[0][1][0], walked[1][1][1] - walked[0][1][1])]
        if ways is None:
            ways = (way, way ^ 1)
        leg, at, want = ways.index(way), walked[1][1], [walked[1][1]]
        while len(want) < len(walked) - 1:
            for _ in ways:
                axis = 0 if ways[leg] in (LEFT, RIGHT) else 1
                ahead = tuple(v + d for v, d in zip(at, STEPS[ways[leg]]))
                home = len(want) > 0 and at[axis] == p.home[axis] and way == ways[leg]
                if not home and all(r < 0 or abs(v - h) <= r for v, h, r in zip(ahead, p.home, p.range)):
                    break
                leg = (leg + 1) % len(ways)
            way = ways[leg]
            at = tuple(v + d for v, d in zip(at, STEPS[way]))
            want.append(at)
        got = [t for _, t in walked[1:]]
        gaps = [b[0] - a[0] for a, b in zip(walked[1:], walked[2:])]
        good = got == want and len(got) > 20 and all(15 <= g <= 17 for g in gaps)
        bad += not good
        print(f"{'ok  ' if good else 'FAIL'} zone {zone}, code {code:#x}, range {p.range} of {p.home}: {len(got)} "
              f"tiles, {min(gaps)}-{max(gaps)} frames a tile"
              + ("" if good else f"\n     {got}\n     not {want}"), flush=True)
    return bad


def spins(nds: Nds) -> int:
    """Those who spin: a quarter in the code's order, every SPIN frames, and no draw by them."""
    bad = 0
    for file, code, x, z in SPINNERS:
        zone = next(k for k in range(ZONES) if nds.u16(ZONE_TABLE + ZONE_SIZE * k + EVENTS) == file)
        sw.warped(nds, zone, x - ASIDE, z - ASIDE, DOWN)
        k = next(k for k in range(1, MOST) if nds.u32(FIRST + SIZE * k) & 1 and nds.u32(FIRST + SIZE * k + CODE) == code
                 and nds.u32(FIRST + SIZE * k + HOME[0]) == x)
        turns = [(0, nds.u32(FIRST + SIZE * k + FACING))]
        for f in range(1, 501):
            nds.run(1)
            now = nds.u32(FIRST + SIZE * k + FACING)
            if now != turns[-1][1]:
                turns.append((f, now))
        order = SPINS[code]
        first = order.index(turns[0][1])
        gaps = {b[0] - a[0] for a, b in zip(turns[1:], turns[2:])}
        good = len(turns) > 8 and all(w == order[(first + n) % 4] for n, (_, w) in enumerate(turns)) and gaps == {SPIN}
        bad += not good
        print(f"{'ok  ' if good else 'FAIL'} zone {zone}, code {code:#x}: {len(turns) - 1} turns, {sorted(gaps)} "
              + "frames apart" + ("" if good else f" {turns}"), flush=True)
    return bad


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    frames = int(sys.argv[2]) if len(sys.argv) > 2 else 1200
    nds.load(str(STATE))
    nds.run(2)
    bad = check(nds, "grass", frames)
    for file, x, z in PLACES:
        zone = next(k for k in range(ZONES) if nds.u16(ZONE_TABLE + ZONE_SIZE * k + EVENTS) == file)
        sw.warped(nds, zone, x, z, 1)
        nds.run(LOADED)
        bad += check(nds, f"zone {zone}", frames)
    bad += patrols(nds) + spins(nds) + meets(nds) + talks(nds)
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
