"""Trainer sight against a player above the trainer (trainer-sight.md, The sight test; map-blocks.md, Kind 3).

The Canalave Gym (zone 35): trainer 257 stands at (22, 16) on the ground floor, range 4, turning on the spot; slider 14
has an end at (22, 12), height 20. Route 202 (zone 343): trainer 1 at (166, 813), facing down. Each case enters by a
warp with the trainer's beaten flag set, writes the player's height, clears the flag, holds the trainer's facing away
for 30 frames, then turns it to the player's column for 60. A sighting is a call of 0x0203E8B0 (field_sight.py).
A case may also write wall grid bytes (overlay 8, 0x0224D035 + 0x400 a floor) of the tiles between, or walk onto the
slider in the trainer's sight, which logs the lift's bit and the ride.
Predicted: seen when the two records' counts of half tiles (+0x68) differ by at most 1, whatever the 16.16 heights and
the wall grids say; so the ride onto the slider is never cut short. Prints a line a case, exits 1 if any differs.
About 3 min.
usage: run.sh map_block_sight.py ROM [CASE...]
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import map_block_canalave as gym  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

REGISTER, FIRST_BEATEN, RECORD_SIZE, RECORDS, LOCAL_ID, FACING = 0x0203E8B0, 0x550, 0x128, 48, 0x8, 0x28
UP, DOWN, LEFT = 0, 1, 2
AWAY, LOOKING, RIDE = 30, 60, 120
SEEN_HALVES = 1
SLIDER, SLIDER_X, OTHER_X, SLIDER_Z, SLIDER_HEIGHT = 14, 22, 7, 12, 20
# zone: (trainer, event, its facing to the player, the player's tile)
PLACES = {35: (257, 3, UP, (SLIDER_X, SLIDER_Z)), 343: (1, 0, DOWN, (166, 818))}
BETWEEN = [(22, 13), (22, 14), (22, 15)]
# name: (zone, tiles added to the player's height, grid writes {floor: byte} on BETWEEN)
STILL = {f"gym-{h}": (35, h, {}) for h in (0, 1, 2, 5, 9, 10, 20)}
STILL |= {f"route-{h}": (343, h, {}) for h in (-1, -0.5, 0, 0.5, 1, 2, 5, 20)}
# One of the record's two heights alone: the 16.16 one (+0x74), or the count of half tiles (+0x68).
STILL |= {f"route-{h}-fixed": (343, h, {}) for h in (0.5, 1, 5)}
STILL |= {f"route-{h}-halves": (343, h, {}) for h in (-0.5, 0.5, 1, 5)}
STILL |= {"gym-0-walled": (35, 0, {0: 1}), "gym-20-opened": (35, 20, {2: 0}),
          "gym-20-opened-below-walled": (35, 20, {2: 0, 0: 1})}


def flag(nds: Nds, trainer: int, on: bool) -> None:
    at, bit = sc.flag(FIRST_BEATEN + trainer)
    nds.write(at, bytes([nds.u8(at) & ~bit & 0xFF | (bit if on else 0)]))


def record(nds: Nds, event: int) -> int:
    for k in range(1, RECORDS):
        at = sc.PLAYER_RECORD + RECORD_SIZE * k
        if nds.u8(at) & 1 and nds.u32(at + LOCAL_ID) == event:
            return at
    raise SystemExit(f"no person {event}")


def start(nds: Nds, zone: int, tile: tuple[int, int], facing: int, height: float, only: str = "") -> tuple[int, int]:
    """The player at `tile`, `height` tiles up, the trainer not beaten; the trainer's record and the field system."""
    trainer, event, _, _ = PLACES[zone]
    field = gym.enter(nds, tile, facing, zone, lambda n: flag(n, trainer, True))
    for field_at, one, name in ((gym.HEIGHT, gym.ONE, "fixed"), (gym.Y_WORD, 2, "halves")):
        if only in ("", name):
            nds.w32(sc.PLAYER_RECORD + field_at, nds.u32(sc.PLAYER_RECORD + field_at) + int(height * one) & 0xFFFFFFFF)
    at = record(nds, event)
    nds.run(4)
    flag(nds, trainer, False)
    return at, field


def still(nds: Nds, name: str) -> bool:
    zone, height, grids = STILL[name]
    _, _, toward, tile = PLACES[zone]
    only = next((o for o in ("fixed", "halves") if name.endswith(o)), "")
    person, _ = start(nds, zone, tile, DOWN, height, only)
    for floor, byte in grids.items():
        for x, z in BETWEEN:
            nds.write(gym.GRIDS + gym.GRID_BYTES * floor + gym.SIDE * z + x, bytes([byte]))
    seen = []
    nds.hook("exec", REGISTER, lambda a, s: seen.append(f))
    for f in range(AWAY + LOOKING):
        nds.w32(person + FACING, toward if f >= AWAY else toward ^ 1)
        nds.run(1)
        if seen:
            break
    nds.hook("exec", REGISTER, None)
    levels = [(nds.u32(r + gym.HEIGHT) / gym.ONE, nds.u32(r + gym.Y_WORD)) for r in (sc.PLAYER_RECORD, person)]
    ok = bool(seen) == (abs(levels[0][1] - levels[1][1]) <= SEEN_HALVES)
    print(f"{'ok  ' if ok else 'FAIL'} {name}: player and trainer at {levels}, "
          f"{f'seen at {seen[0] - AWAY}' if seen else 'not seen'}", flush=True)
    return ok


def ride(nds: Nds) -> bool:
    person, field = start(nds, 35, (SLIDER_X + 1, SLIDER_Z), LEFT, SLIDER_HEIGHT)
    b = gym.block(nds)
    nds.w32(b + 4, nds.u32(b + 4) | 1 << SLIDER)
    work = nds.u32(nds.u32(field + gym.KIND_WORK[0]) + gym.KIND_WORK[1])
    nds.write(work + gym.TRIPLES + 3 * SLIDER, bytes((SLIDER_X, SLIDER_HEIGHT, SLIDER_Z)))
    seen = []
    nds.hook("exec", REGISTER, lambda a, s: seen.append(f))
    nds.hold("left")
    flipped = None
    for f in range(RIDE):
        if f == 6:
            nds.hold()
        nds.w32(person + FACING, UP)
        nds.run(1)
        if flipped is None and not nds.u32(b + 4) >> SLIDER & 1:
            flipped = f
    nds.hook("exec", REGISTER, None)
    ok = flipped is not None and gym.tile(nds) == (OTHER_X, SLIDER_Z) and not seen
    print(f"{'ok  ' if ok else 'FAIL'} ride: the bit flips at {flipped}, the player ends at "
          f"{gym.tile(nds)}, seen {seen or 'never'}", flush=True)
    return ok


def main() -> int:
    nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
    results = [ride(nds) if name == "ride" else still(nds, name) for name in sys.argv[2:] or [*STILL, "ride"]]
    return 0 if all(results) else 1


if __name__ == "__main__":
    sys.exit(main())
