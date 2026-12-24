"""People who walk a round of four ways (movement codes 0x15 to 0x2C; field-movement.md, People who move by themselves).
Every one of the ROM's event files, met in play: the tiles they walk to are the rule's, over at least one round from home
to home. The rule: from home the code's first way; on to the next way when the next tile leaves the range, or when a step
brought them back on home's column (a way left or right) or row. The ways are read from the game's list and compared with
ORDERS. Then every code is given to one person as the zone's events are read, with a home on open ground: the codes of
CLOSED walk the rule's round, and the nine others, whose second way is the first one back, walk past home's column or
row and are not on the rule's round. No event has one of the nine. About 6 min.
usage: run.sh field_rounds.py ROM [CODE...]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
from check_encounters import ZONE_SIZE, ZONE_TABLE  # noqa: E402
from check_events import EVENTS, read_events  # noqa: E402
from check_maps import BLOCKS, MATRICES, SIDE, read_block, read_matrix  # noqa: E402
from field_people import FIRST, MOST, SIZE  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
import script_warp as sw  # noqa: E402

UP, DOWN, LEFT, RIGHT = range(4)
STEPS = {UP: (0, -1), DOWN: (0, 1), LEFT: (-1, 0), RIGHT: (1, 0)}
ORDERS = {0x15: "URLD", 0x16: "RLDU", 0x17: "DURL", 0x18: "LDUR", 0x19: "LRDU", 0x1A: "LRDU", 0x1B: "DULR",
          0x1C: "RDUL", 0x1D: "LUDR", 0x1E: "UDRL", 0x1F: "RLUD", 0x20: "DRLU", 0x21: "RUDL", 0x22: "UDLR",
          0x23: "LRUD", 0x24: "DLRU", 0x25: "ULDR", 0x26: "DRUL", 0x27: "LDRU", 0x28: "RULD", 0x29: "URDL",
          0x2A: "DLUR", 0x2B: "LURD", 0x2C: "RDLU"}
BACK = {"U": "D", "D": "U", "L": "R", "R": "L"}
CLOSED = [code for code, ways in ORDERS.items() if BACK[ways[0]] != ways[1]]
# The game's lists of ways: a number and a pointer each; the round codes' numbers go up with the code from FIRST_LIST.
LISTS, FIRST_LIST, FIRST_CODE = 0x020EEB08, 0xE, 0x15
ZONES, FILE = 593, 0x10
CODE, HOME, RANGE, GOAL = 0x14, (0x4C, 0x54), (0x44, 0x48), (0x64, 0x6C)
# Where the player is put, from the person's home: out of sight's row and column, tried in turn.
ASIDE = ((-3, -3), (3, -3), (-3, 3), (3, 3), (-1, -4), (1, 4), (-5, -1), (5, 1), (-6, -6), (6, 6))
A_TILE, MOST_FRAMES = 16, 2400
# The person who is given the codes: zone, home and code in the event, where the event is in RAM and its fields; the
# range they get, and the outdoor grid's member.
GIVEN_ZONE, GIVEN_HOME, GIVEN_CODE, EVENT = 400, (612, 397), 0x1C, 0x022A1018
EVENT_CODE, EVENT_RANGE, EVENT_HOME = 4, 20, 24
GIVEN_RANGE, GIVEN_STEPS, OUTDOORS = (2, 3), 48, 0


def round_of(ways: list[int], home: tuple[int, int], reach: tuple[int, int]) -> list[tuple[int, int]]:
    """The tiles of one round, from the first after home to home."""
    at, leg, out, walked = home, 0, [], False
    while len(out) < 200:
        for _ in ways:
            axis = 0 if ways[leg] in (LEFT, RIGHT) else 1
            ahead = tuple(v + d for v, d in zip(at, STEPS[ways[leg]]))
            back = walked and at[axis] == home[axis]
            if not back and all(r < 0 or abs(v - h) <= r for v, h, r in zip(ahead, home, reach)):
                break
            leg, walked = (leg + 1) % len(ways), False
        else:
            return []
        at, walked = ahead, True
        out.append(at)
        if at == home:
            return out
    return []


def signed(nds: Nds, at: int) -> int:
    return int.from_bytes(nds.read(at, 4), "little", signed=True)


def follow(nds: Nds, zone: int, code: int, home: tuple[int, int], ways: list[int]) -> tuple[bool, str]:
    said = "no one there"
    for dx, dz in ASIDE:
        sw.warped(nds, zone, home[0] + dx, home[1] + dz, DOWN)
        k = next((k for k in range(1, MOST) if nds.u32(FIRST + SIZE * k) & 1 and nds.u32(FIRST + SIZE * k + CODE) == code
                  and tuple(nds.u32(FIRST + SIZE * k + h) for h in HOME) == home), None)
        if k is None:
            continue
        at = FIRST + SIZE * k
        reach = tuple(signed(nds, at + r) for r in RANGE)
        loop = round_of(ways, home, reach)
        if not loop:
            return False, f"range {reach}: the rule gives no round"
        walked: list[tuple[int, int]] = []
        for _ in range(min(MOST_FRAMES, A_TILE * (2 * len(loop) + 4))):
            nds.run(1)
            now = tuple(nds.u32(at + g) for g in GOAL)
            if not walked or now != walked[-1]:
                walked.append(now)
        # One round and a step after, from any tile of it.
        n = len(loop)
        fits = any(all(t == loop[(s + i) % n] for i, t in enumerate(walked)) for s in range(n))
        said = f"range {reach}, a round of {n}: {len(walked)} tiles"
        if len(walked) > n:
            return fits, said + ("" if fits else f"\n     {walked}\n     not {loop}")
    return False, said + ", less than a round"


def open_ground(rom: Rom, archive, people: list[bytes]) -> tuple[int, int]:
    """The tile nearest GIVEN_HOME in its map block with nothing in GIVEN_RANGE of it."""
    width, _, _, _, grid = read_matrix(archive(MATRICES).member(OUTDOORS))
    bx, bz = (v // SIDE for v in GIVEN_HOME)
    tiles = struct.unpack(f"<{SIDE * SIDE}H", read_block(archive(BLOCKS).member(grid[bz * width + bx]))[0])
    taken = {struct.unpack_from("<2H", m, EVENT_HOME) for m in people}

    def free(x: int, z: int) -> bool:
        inside = (x // SIDE, z // SIDE) == (bx, bz)
        return inside and tiles[z % SIDE * SIDE + x % SIDE] in (0, 2) and (x, z) not in taken  # 2 is grass

    (rx, rz), corner = GIVEN_RANGE, (bx * SIDE, bz * SIDE)
    spots = [(x, z) for x in range(corner[0], corner[0] + SIDE) for z in range(corner[1], corner[1] + SIDE)
             if all(free(x + i, z + j) for i in range(-rx, rx + 1) for j in range(-rz, rz + 1))]
    return min(spots, key=lambda s: abs(s[0] - GIVEN_HOME[0]) + abs(s[1] - GIVEN_HOME[1]))


def given(nds: Nds, code: int, home: tuple[int, int]) -> tuple[bool, str]:
    def change(addr, size):
        if (nds.u16(EVENT + EVENT_CODE), nds.u16(EVENT + EVENT_HOME)) == (GIVEN_CODE, GIVEN_HOME[0]):
            nds.write(EVENT + EVENT_CODE, struct.pack("<H", code))
            nds.write(EVENT + EVENT_RANGE, struct.pack("<4H", *GIVEN_RANGE, *home))

    nds.hook("read", EVENT, change, 2)
    sw.warped(nds, GIVEN_ZONE, home[0] - GIVEN_RANGE[0] - 1, home[1] - GIVEN_RANGE[1] - 1, DOWN)
    nds.hook("read", EVENT, None)
    at = next((a for a in (FIRST + SIZE * k for k in range(1, MOST)) if nds.u32(a) & 1 and nds.u32(a + CODE) == code
               and tuple(nds.u32(a + h) for h in HOME) == home), None)
    if at is None:
        return False, "no one there"
    walked: list[tuple[int, int]] = []
    for _ in range(A_TILE * GIVEN_STEPS):
        nds.run(1)
        now = tuple(nds.u32(at + g) for g in GOAL)
        if not walked or now != walked[-1]:
            walked.append(now)
    loop = round_of(["UDLR".index(w) for w in ORDERS[code]], home, GIVEN_RANGE)
    n = len(loop)
    on_round = len(walked) > n > 0 and any(all(t == loop[(s + i) % n] for i, t in enumerate(walked)) for s in range(n))
    said = f"{ORDERS[code]}, {len(walked)} tiles, " + (f"the round of {n}" if on_round else "no closed round")
    return on_round == (code in CLOSED), said


def main() -> int:
    rom = Rom(Path(sys.argv[1]).read_bytes())
    ids = {path: i for i, path in rom.names.items()}

    def archive(path: str) -> Narc:
        return Narc(rom.file(ids[path]))

    files = archive(EVENTS)
    codes = [int(c, 0) for c in sys.argv[2:]] or list(ORDERS)
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    nds.load(str(sw.sc.HOUSE))
    bad = 0
    for code, order in ORDERS.items():
        entry = LISTS + 8 * (code - FIRST_CODE + FIRST_LIST)
        ways = [nds.u32(nds.u32(entry + 4) + 4 * i) for i in range(4)]
        if nds.u32(entry) != code - FIRST_CODE + FIRST_LIST or "".join("UDLR"[w] for w in ways) != order:
            bad += 1
            print(f"FAIL code {code:#x}: the game's list is {nds.u32(entry):#x}, {ways}, not {order}", flush=True)
    print(f"{'FAIL' if bad else 'ok  '} the {len(ORDERS)} lists of ways", flush=True)
    people = read_events(files.member(nds.u16(ZONE_TABLE + ZONE_SIZE * GIVEN_ZONE + FILE)))["people"]
    home = open_ground(rom, archive, people)
    for code in codes:
        good, said = given(nds, code, home)
        bad += not good
        print(f"{'ok  ' if good else 'FAIL'} given {code:#x}: {said}", flush=True)
    met: set[int] = set()
    for zone in range(ZONES):
        file = nds.u16(ZONE_TABLE + ZONE_SIZE * zone + FILE)
        if file in met:
            continue
        met.add(file)
        for m in read_events(files.member(file))["people"]:
            words = struct.unpack("<16H", m)
            code, home = words[2], (words[12], words[13])
            if code not in codes:
                continue
            good, said = follow(nds, zone, code, home, ["UDLR".index(w) for w in ORDERS[code]])
            bad += not good
            print(f"{'ok  ' if good else 'FAIL'} zone {zone}, code {code:#x} at {home}: {said}", flush=True)
    print("ENDED", flush=True)
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
