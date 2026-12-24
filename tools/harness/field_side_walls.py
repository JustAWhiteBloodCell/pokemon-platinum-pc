"""Side walls (field-movement.md, Side walls), from the house state of script_commands.py: the test-bed script after 73
is rewritten to `190 ZONE 0 X Z FACING`. 240 frames later the way faced is held 4 frames, and the player's tile and the
bump (sound 0x601) are read for 60. Behaviours 0x31 and 0x30 in zone 47, 0x49 and 0x4A in zone 167: each stops a step
out through its wall and a step in through it, and no other. About 30 s.
usage: run.sh field_side_walls.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

UP, DOWN, LEFT, RIGHT = range(4)
KEYS = ("up", "down", "left", "right")
TILE_X, TILE_Z, SCRIPT_AT, READY, HELD, WATCHED = 0x64, 0x6C, 8, 240, 4, 60
PLAY, BUMP = 0x02005748, 0x601
CANALAVE, SNOWPOINT = 47, 167
# Zone, tile, way held, whether a wall stops it.
CASES = {
	"out of 0x31, left": (CANALAVE, 3, 3, LEFT, True), "out of 0x31, right": (CANALAVE, 3, 3, RIGHT, False),
	"into 0x31, right": (CANALAVE, 2, 4, RIGHT, True), "into 0x31, left": (CANALAVE, 4, 4, LEFT, False),
	"out of 0x31, down": (CANALAVE, 3, 3, DOWN, False),
	"out of 0x30, right": (CANALAVE, 7, 3, RIGHT, True), "out of 0x30, left": (CANALAVE, 7, 3, LEFT, False),
	"into 0x30, left": (CANALAVE, 8, 4, LEFT, True), "into 0x30, right": (CANALAVE, 6, 4, RIGHT, False),
	"out of 0x49, up": (SNOWPOINT, 3, 22, UP, True), "out of 0x49, down": (SNOWPOINT, 3, 22, DOWN, True),
	"out of 0x49, left": (SNOWPOINT, 3, 22, LEFT, False), "into 0x49, down": (SNOWPOINT, 3, 21, DOWN, True),
	"into 0x49, up": (SNOWPOINT, 9, 17, UP, True),
	"out of 0x4A, left": (SNOWPOINT, 11, 23, LEFT, True), "out of 0x4A, right": (SNOWPOINT, 11, 23, RIGHT, True),
	"out of 0x4A, up": (SNOWPOINT, 11, 23, UP, False), "into 0x4A, right": (SNOWPOINT, 10, 23, RIGHT, True),
	"into 0x4A, left": (SNOWPOINT, 12, 23, LEFT, True),
}


def warp(nds: Nds, zone: int, x: int, z: int, facing: int) -> None:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	at = sc.handler(nds, 73)
	nds.hook("exec", at, lambda a, n: nds.write(nds.u32(nds.register("r0") + SCRIPT_AT) + 2,
	                                            words(190, zone, 0, x, z, facing) + words(2)))
	nds.hold("a")
	nds.run(HELD)
	nds.hold()
	nds.run(READY - HELD)
	nds.hook("exec", at, None)


def tile(nds: Nds) -> tuple[int, int]:
	return nds.u32(sc.PLAYER_RECORD + TILE_X), nds.u32(sc.PLAYER_RECORD + TILE_Z)


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	bad = 0
	for name, (zone, x, z, way, stopped) in CASES.items():
		warp(nds, zone, x, z, way)
		before, bumps = tile(nds), []
		nds.hook("exec", PLAY, lambda a, n: bumps.append(1) if nds.register("r0") == BUMP else None)
		nds.hold(KEYS[way])
		nds.run(HELD)
		nds.hold()
		nds.run(WATCHED)
		nds.hook("exec", PLAY, None)
		stayed = tile(nds) == before
		ok = before == (x, z) and stayed == stopped and bool(bumps) == stopped
		bad += not ok
		print(f"{'ok ' if ok else 'BAD'} {name}: {before} -> {tile(nds)}, bumps {len(bumps)}", flush=True)
	print("all as expected" if bad == 0 else f"{bad} not as expected")
	return bad != 0


if __name__ == "__main__":
	sys.exit(main())
