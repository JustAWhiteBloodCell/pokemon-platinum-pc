"""Tiles a walker enters and the bike does not, and narrow bridges (field-movement.md, The bicycle), from the house
state of script_commands.py: the test-bed script after 73 is rewritten to `190 ZONE 0 X Z FACING`, with `200 1` after
it for the bike, then 2. 200 frames later the keys of the case are held, the map object's tile and facing (+0x28)
traced and the sound routine (0x02005748) hooked.
Checked, each from a fresh load:
- deep grass (behaviour 3) in zone 407 at (822, 418): walking, the player goes on through it with sound 0x653 each
  step; on the bike (gear 0), one tile on, then bumps with sound 0x601 every 33 or 34 frames and stays;
- behaviour 0xA4 in zone 371 at (538, 846): walking, through it with sound 0x655 each step; on the bike, the same
  bumps;
- zone 371's bridge along x (0x70 at (472, 845), then 0x7A): walking right from 471, the player stops on 0x70 and
  bumps with 0x601; on the bike (gear 0) the player rides onto 0x7A, 6 frames a tile, and there up, then down, held
  for 40 frames each does nothing: no tile, no facing change, no sound; right again rides on;
- its bridge along z (0x70 at (489, 854), then 0x76): on the bike up from 856 onto 0x76; left, then right, does
  nothing; up again rides on.
About 1 min. usage: run.sh field_bike_tiles.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

ON = bytes([0xC8, 0x00, 0x01])  # 200 and its byte
PLAY = 0x02005748  # the sound routine; r0 the sound
FIELD_SYSTEM, PLAYER, MAP_OBJECT, STATE, TILE_X, TILE_Z, FACING = 0x80, 0x3C, 0x30, 0x1C, 0x58, 0x60, 0x28
UP, RIGHT, HELD = 0, 3, 120
MARSH, ALONG_X_END, ALONG_Z_START = 371, (472, 845), (489, 856)
BUMP_SOUND, BUMP_GAPS = 0x601, {33, 34}
# (what, zone, the tile tried, its step sound)
CASES = [("deep grass (3)", 407, (822, 418), 0x653), ("0xA4", 371, (538, 846), 0x655)]


def start(nds: Nds, zone: int, x: int, z: int, bike: bool, facing: int = RIGHT) -> tuple[int, int]:
	"""The player warped to (x, z); returns the player record and map object."""
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	got = {}

	def on73(addr, size):
		got["fs"] = nds.u32(nds.register("r0") + FIELD_SYSTEM)
		script = words(190, zone, 0, x, z, facing) + (ON if bike else b"") + words(2)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

	at = sc.handler(nds, 73)
	nds.hook("exec", at, on73)
	nds.hold("a")
	for f in range(200):
		if f == 4:
			nds.hold()
		nds.run(1)
	nds.hook("exec", at, None)
	player = nds.u32(got["fs"] + PLAYER)
	return player, nds.u32(player + MAP_OBJECT)


def ride(nds: Nds, obj: int) -> tuple[list[int], list[tuple[int, int]]]:
	"""Tile x each frame with right held, and the sounds as (frame, sound)."""
	xs, sounds = [], []
	nds.hook("exec", PLAY, lambda a, n: sounds.append((len(xs), nds.register("r0"))))
	nds.hold("right")
	for _ in range(HELD):
		nds.run(1)
		xs.append(nds.u32(obj + TILE_X))
	nds.hold()
	nds.hook("exec", PLAY, None)
	return xs, sounds


def trace(nds: Nds, obj: int, plan: list[tuple[tuple[str, ...], int]]) -> tuple[list[tuple[int, ...]], list[int]]:
	"""(frame, x, z, facing) whenever one changes, and the sounds, over the plan's keys."""
	rows, sounds, last, frame = [], [], None, 0
	nds.hook("exec", PLAY, lambda a, n: sounds.append(nds.register("r0")))
	for keys, frames in plan:
		nds.hold(*keys)
		for _ in range(frames):
			nds.run(1)
			row = (nds.u32(obj + TILE_X), nds.u32(obj + TILE_Z), nds.u8(obj + FACING))
			if row != last:
				rows.append((frame, *row))
				last = row
			frame += 1
	nds.hold()
	nds.hook("exec", PLAY, None)
	return rows, sounds


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	failed = 0

	def check(name: str, ok: bool, got) -> None:
		nonlocal failed
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

	for what, zone, (x, z), step in CASES:
		player, obj = start(nds, zone, x - 2, z, False)
		xs, sounds = ride(nds, obj)
		heard = {s for _, s in sounds if s != BUMP_SOUND}
		check(f"{what}: walked through", xs[-1] > x and heard == {step}, (xs[-1], [hex(s) for s in heard]))
		player, obj = start(nds, zone, x - 2, z, True)
		xs, sounds = ride(nds, obj)
		bumps = [f for f, s in sounds if s == BUMP_SOUND]
		gaps = {b - a for a, b in zip(bumps, bumps[1:])}
		check(f"{what}: the bike bumps", nds.u32(player + STATE) == 1 and max(xs) == x - 1 and
		      len(bumps) >= 3 and gaps <= BUMP_GAPS and len(bumps) == len(sounds), (max(xs), sounds))
	ex, ez = ALONG_X_END
	player, obj = start(nds, MARSH, ex - 1, ez, False)
	rows, sounds = trace(nds, obj, [(("right",), 60)])
	check("walking: stops on the bridge's end, bumps at the plank",
	      rows[-1][1:3] == (ex, ez) and bool(sounds) and set(sounds) == {BUMP_SOUND}, (rows, sounds))
	player, obj = start(nds, MARSH, ex - 1, ez, True)
	rows, sounds = trace(nds, obj, [(("right",), 20), ((), 30), (("up",), 40), ((), 10), (("down",), 40), ((), 10),
	                                (("right",), 20)])
	stood = [r for r in rows if 50 <= r[0] < 150]
	check("along x on the bike: onto 0x7A, 6 a tile; up and down do nothing", rows[1][0] == 6 and rows[2][1] == ex + 1
	      and not stood and rows[-1][1] > rows[4][1] and {r[3] for r in rows} == {RIGHT} and sounds == [], (rows, sounds))
	zx, zz = ALONG_Z_START
	player, obj = start(nds, MARSH, zx, zz, True, UP)
	rows, sounds = trace(nds, obj, [(("up",), 20), ((), 30), (("left",), 40), ((), 10), (("right",), 40), ((), 10),
	                                (("up",), 20)])
	stood = [r for r in rows if 50 <= r[0] < 150]
	check("along z on the bike: onto 0x76; left and right do nothing", rows[3][2] == zz - 3 and not stood
	      and rows[-1][2] < rows[4][2] and {r[3] for r in rows} == {UP} and sounds == [], (rows, sounds))
	return failed


if __name__ == "__main__":
	sys.exit(1 if main() else 0)
