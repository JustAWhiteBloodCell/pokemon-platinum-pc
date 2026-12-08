"""Ledges (field-movement.md, Ledges), from the house state of script_commands.py: the test-bed script after 73 is
rewritten to `190 342 0 105 848 1` (Route 201, two tiles above a row of ledge tiles at z 851, behaviour 0x3B with
bit 15 set, facing down), with `200 1` after it for the bike, then 2. 200 frames later the keys of the case are held
and the player's map object traced each frame: tile z, the position's z (16.16, +0x78), the jump's height (+0x80,
20.12) and the player record's speed level (+0x24).
Checked, each from a fresh load:
- walking down: a tile every 16 frames to z 850, then 32 frames from 850.5 to 852.5 (two tiles, over the ledge), the
  height by pairs of frames from the one at 850.5: 0, 6, 8, 10, 11, 12, 12, 12, 11, 10, 9, 8, 6, 4, 0, 0 pixels;
  the sound routine (0x02005748) starts 0x60B 2 frames after that one and 0x647 on the frame at 852.5, and no other;
- on the bike in gear 0: 6 frames a tile, the jump 32 frames, the level 2 before and after;
- on the bike in gear 1: the level 2 at the ledge and 3 after it, the jump 32 frames, then 4 frames a tile;
- standing at z 852 below the ledge, up held for 40 frames: the player stays at z 852.
Not checked: running, as the house state has no running shoes. About 1 min. usage: run.sh field_ledge.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

PLAY = 0x02005748  # the sound routine; r0 the sound
JUMP_SOUND, LANDING_SOUND, SOUND_AT = 0x60B, 0x647, 2
ON = bytes([0xC8, 0x00, 0x01])  # 200 and its byte
FIELD_SYSTEM, PLAYER, MAP_OBJECT = 0x80, 0x3C, 0x30  # context -> field system -> player record -> map object
SPEED = 0x24  # in the player record
TILE_Z, POSITION_Z, HEIGHT = 0x60, 0x78, 0x80  # in the map object
ROUTE_201, START_X, START_Z, DOWN = 342, 105, 848, 1
ABOVE, BELOW = 850, 852  # the tiles either side of the ledge row
ONE = 0x10000  # 1.0 in 16.16
PIXEL = 0x1000  # a pixel in the height's 20.12
WALK_TILE, STEADY_TILE, TOP_TILE, JUMP = 16, 6, 4, 32
HEIGHTS, HEIGHT_FRAMES = [0, 6, 8, 10, 11, 12, 12, 12, 11, 10, 9, 8, 6, 4, 0, 0], 2


def start(nds: Nds, bike: bool) -> tuple[int, int]:
	"""Route 201 above the ledge; returns the player record and map object."""
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	got = {}

	def on73(addr, size):
		got["fs"] = nds.u32(nds.register("r0") + FIELD_SYSTEM)
		script = words(190, ROUTE_201, 0, START_X, START_Z, DOWN) + (ON if bike else b"") + words(2)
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


def trace(nds: Nds, player: int, obj: int, keys: tuple[str, ...], frames: int,
          sounds: list | None = None) -> list[tuple[int, int, int, int]]:
	"""(tile z, position z, height, level) for each frame with the keys held; each sound started, as (frame, sound),
	into `sounds`."""
	nds.hold(*keys)
	rows = []
	if sounds is not None:
		nds.hook("exec", PLAY, lambda a, n: sounds.append((len(rows), nds.register("r0"))))
	for _ in range(frames):
		nds.run(1)
		height = nds.u32(obj + HEIGHT)
		rows.append((nds.u32(obj + TILE_Z), nds.u32(obj + POSITION_Z), height - (1 << 32) if height >> 31 else height,
		             nds.u32(player + SPEED)))
	nds.hold()
	nds.hook("exec", PLAY, None)
	return rows


def at(rows, z: int) -> int:
	"""The first frame the position is the middle of tile z."""
	return next(i for i, r in enumerate(rows) if r[1] == z * ONE + ONE // 2)


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	failed = 0

	def check(name: str, ok: bool, got) -> None:
		nonlocal failed
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

	def case(bike: bool, keys: tuple[str, ...], gear: bool = False, sounds: list | None = None):
		player, obj = start(nds, bike)
		if gear:
			nds.hold("b")
			nds.run(2)
			nds.hold()
			nds.run(10)
		return player, obj, trace(nds, player, obj, keys, 90, sounds)

	sounds = []
	player, obj, rows = case(False, ("down",), sounds=sounds)
	step, jump = at(rows, START_Z + 1) - at(rows, START_Z), at(rows, BELOW) - at(rows, ABOVE)
	took = at(rows, ABOVE)
	heights = [r[2] / PIXEL for r in rows[took:took + JUMP + 1]]
	want = [float(h) for h in HEIGHTS for _ in range(HEIGHT_FRAMES)] + [0.0]
	check("walking: 16 a tile, the jump 2 tiles in 32", (step, jump) == (WALK_TILE, JUMP), (step, jump))
	check("walking: the jump's height", heights == want, heights)
	heard = [(f - took, sound) for f, sound in sounds]
	check("walking: 0x60B 2 frames in, 0x647 on landing", heard == [(SOUND_AT, JUMP_SOUND), (JUMP, LANDING_SOUND)],
	      heard)

	player, obj, rows = case(True, ("down",))
	step, jump = at(rows, ABOVE) - at(rows, ABOVE - 1), at(rows, BELOW) - at(rows, ABOVE)
	levels = (rows[at(rows, ABOVE)][3], rows[at(rows, BELOW)][3])
	check("gear 0: 6 a tile, the jump 32, level 2", (step, jump, levels) == (STEADY_TILE, JUMP, (2, 2)),
	      (step, jump, levels))

	player, obj, rows = case(True, ("down",), gear=True)
	jump, after = at(rows, BELOW) - at(rows, ABOVE), at(rows, BELOW + 2) - at(rows, BELOW + 1)
	levels = (rows[at(rows, ABOVE)][3], rows[at(rows, BELOW)][3])
	check("gear 1: the jump 32 takes the level 2 to 3, then 4 a tile", (jump, after, levels) == (JUMP, TOP_TILE, (2, 3)),
	      (jump, after, levels))

	player, obj = start(nds, False)
	nds.hold("down")
	while nds.u32(obj + POSITION_Z) != BELOW * ONE + ONE // 2:
		nds.run(1)
	nds.hold()
	nds.run(20)
	stood = nds.u32(obj + TILE_Z)
	trace(nds, player, obj, ("up",), 40)
	check("up from below: blocked", (stood, nds.u32(obj + TILE_Z)) == (BELOW, BELOW), (stood, nds.u32(obj + TILE_Z)))
	return failed


if __name__ == "__main__":
	sys.exit(1 if main() else 0)
