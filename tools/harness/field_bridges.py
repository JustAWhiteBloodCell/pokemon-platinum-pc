"""Walking over and under bridges (field-movement.md, Bridges), from the house state of script_commands.py, the player
warped by 190 as in field_bike_tiles.py. The player's object keeps a bit, 0x10000000 of its status word.
Checked, each from a fresh load:
- Route 208 (zone 354), from (394, 724), right held on foot: the bit comes on at the bridge's end, behaviour 0x70, at
  x 395; the player crosses the tiles of 0x73, and the bit goes off on the ground behind it;
- the same, with the bit cleared in memory on x 397: the player bumps at the first tile of 0x73;
- Route 210 (zone 363), from (503, 530) and (503, 532), left held: no bit, and the player walks and rides under the
  plank of 0x76 at x 501;
- onto that plank from its end, down held: on foot the player bumps at it; on the bike they ride on, and left does nothing
  where the ground lies beside it.
About 2 min. usage: run.sh field_bridges.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_bike_tiles as fb  # noqa: E402
from nds import Nds  # noqa: E402

BIT = 0x10000000
HEIGHT = 0x68  # of the object's position, y second
DOWN, LEFT = 1, 2
OVER, OVER_FROM, OVER_END = 354, (394, 724), 395
UNDER, PLANK_X, UNDER_ROWS, PLANK_FOOT = 363, 501, (530, 532), 521


def walk(nds: Nds, obj: int, key: str, frames: int, clear_at: int | None = None) -> list[tuple]:
	"""(x, z, the bit, height in tiles) at each change with `key` held; the bit is cleared at x `clear_at`."""
	rows = []
	nds.hold(key)
	for _ in range(frames):
		nds.run(1)
		x, z, status = nds.u32(obj + fb.TILE_X), nds.u32(obj + fb.TILE_Z), nds.u32(obj)
		if x == clear_at and status & BIT:
			nds.w32(obj, status & ~BIT)
		y = struct.unpack("<i", nds.read(obj + HEIGHT, 4))[0] / 0x10000
		row = (x, z, bool(nds.u32(obj) & BIT), y)
		if not rows or row[:3] != rows[-1][:3]:
			rows.append(row)
	nds.hold()
	return rows


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	failed = 0

	def check(name: str, ok: bool, got) -> None:
		nonlocal failed
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

	_, obj = fb.start(nds, OVER, *OVER_FROM, False)
	rows = walk(nds, obj, "right", 200)
	check("208 over", any(r[0] == OVER_END and r[2] for r in rows) and rows[-1][0] > 401, rows)
	_, obj = fb.start(nds, OVER, *OVER_FROM, False)
	rows = walk(nds, obj, "right", 120, clear_at=397)
	check("208, the bit cleared: a bump at 0x73", rows[-1][0] == 397, rows)
	for z in UNDER_ROWS:
		for bike in (False, True):
			_, obj = fb.start(nds, UNDER, PLANK_X + 2, z, bike, LEFT)
			rows = walk(nds, obj, "left", 100)
			check(f"210 under, z {z}, {'the bike' if bike else 'on foot'}",
			      rows[-1][0] < PLANK_X and not any(r[2] for r in rows), rows)
	_, obj = fb.start(nds, UNDER, PLANK_X, PLANK_FOOT, False, DOWN)
	rows = walk(nds, obj, "down", 80)
	check("210 onto the plank on foot: a bump at it", rows[-1][1] == PLANK_FOOT + 1 and rows[-1][2], rows)
	_, obj = fb.start(nds, UNDER, PLANK_X, PLANK_FOOT, True, DOWN)
	rows = walk(nds, obj, "down", 58)
	nds.run(40)
	across = walk(nds, obj, "left", 40)
	check("210 along the plank on the bike, not off it", rows[-1][1] > PLANK_FOOT + 6 and len(across) == 1
	      and across[0][2], (rows, across))
	return failed


if __name__ == "__main__":
	sys.exit(main())
