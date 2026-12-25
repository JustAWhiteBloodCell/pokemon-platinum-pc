"""The field camera's height (overworld-view.md, The field camera): it follows the player's late, the place does not.

Each frame of a walk down and up the slope of zone 356 (two tiles high, z 679 to 681), of a ledge of Route 201 and of a
ride on the Canalave Gym's lift 1: the player's position and the point the camera looks at. Checked, on every frame: the
camera has the x and z the player had at most two frames before, as they move on every other frame, and the height they
had 12 frames before that; on the slope the player's height is the ground's at their very place; on the ledge neither
height changes. About 1 min. usage: run.sh zone_camera_late.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import map_block_canalave as mbc  # noqa: E402
import moving_props as mp  # noqa: E402
import zone_camera as zc  # noqa: E402
from nds import Nds  # noqa: E402

LATE, PLACE, ONE = 12, 0x70, 0x10000  # PLACE: x, y and z in the map object, 16.16
FINE = 0.01  # of a tile: the plates' own rounding
SLOPE, SLOPE_X, TOP, FOOT, HIGH = 356, 553, 679, 681, 2
LEDGE = (342, 105, 848)


def film(nds: Nds, field: int, key: str, held: int, frames: int) -> tuple[list, list]:
	"""The player's (x, y, z) and the camera's target on each frame, in tiles."""
	block = zc.find_camera(bytes(nds.region("main")))[0]
	thing = nds.u32(nds.u32(field + mp.PLAYER) + mp.MAP_OBJECT)
	players, cameras = [], []
	nds.hold(key)
	for frame in range(frames):
		if frame == held:
			nds.hold()
		nds.run(1)
		players.append(tuple(zc.s32(nds.read(thing + PLACE + 4 * k, 4), 0) / ONE for k in range(3)))
		cameras.append(tuple(v / ONE for v in zc.read_camera(nds, block)["target"]))
	nds.hold()
	return players, cameras


def follows(players: list, cameras: list, axis: int, late: int) -> bool:
	"""Whether the camera's axis is the player's `late` frames before, or one or two more: a step moves the player after the
	camera has looked, a lift before."""
	return all(any(abs(cameras[f][axis] - players[f - late - lag][axis]) < FINE for lag in (0, 1, 2))
	           for f in range(late + 2, len(cameras)))


def main() -> int:
	nds, failed = Nds(sys.argv[1], jit=False), 0

	def check(name: str, ok: bool, got) -> None:
		nonlocal failed
		failed += not ok
		print(f"\n{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

	def camera(name: str, players: list, cameras: list) -> None:
		check(f"{name}, the camera's place", follows(players, cameras, 0, 0) and follows(players, cameras, 2, 0), "x and z")
		check(f"{name}, its height {LATE} frames later", follows(players, cameras, 1, LATE),
		      max(abs(p[1] - c[1]) for p, c in zip(players, cameras)))

	for name, start, key, held in (("slope down", 677, "down", 60), ("slope up", 682, "up", 60)):
		players, cameras = film(nds, mp.Field(nds, SLOPE, SLOPE_X, start).at, key, held, 110)
		off = max(abs(y - min(max(FOOT - z, 0), HIGH)) for _, y, z in players)
		check(f"{name}, the player on the ground", off < FINE and len({p[1] for p in players}) > 4, off)
		camera(name, players, cameras)
	players, cameras = film(nds, mp.Field(nds, *LEDGE).at, "down", 70, 120)
	check("ledge, no height changes", len({p[1] for p in players + cameras}) == 1 and players[-1][2] > LEDGE[2] + 3,
	      players[-1])
	players, cameras = film(nds, mbc.enter(nds, mbc.START, mbc.FACING_UP), "up", 16, 110)
	check("lift, the player rises", players[-1][1] == mbc.TOP, players[-1])
	camera("lift", players, cameras)
	nds.close()
	return failed


if __name__ == "__main__":
	sys.exit(main())
