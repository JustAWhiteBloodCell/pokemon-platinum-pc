"""The Snowpoint Gym's slides and snowballs (ice-and-snow.md, Rises and Snowballs), from the house state of
script_commands.py: the test-bed script after 73 is rewritten to `190 167 0 X Z FACING`.
- counts: from (5, 8) facing right with the slide count (the player's record + 0x24) set to 0-3 as the slide starts:
  with 0 the snowball at (9, 8) stops it and all 19 stay, with 1-3 the five of the row break, each with sound 0x65B,
  and the slide ends at (19, 8), 6, 4 and 4 frames a tile;
- rise: right from (14, 12) with no count, onto the slope's tile (16, 12): it does not climb, and goes back to
  (15, 12), in 32 frames: its position changes every other frame, last 30 after the
  tile's;
- walk: from the door to the leader by ROUTE, found by a search of the engine's rules: each press's stop and the
  snowballs left are as the engine has them (tests/field_test_rom.cpp walks the same).
About 2 min.
usage: run.sh field_snowballs.py ROM
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from field_side_walls import tile  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

UP, RIGHT, GYM = 0, 3, 167
KEYS = {"U": "up", "D": "down", "L": "left", "R": "right"}
FIELD, PLAYER, COUNT, SCRIPT_AT = 0x80, 0x3C, 0x24, 8
RECORD, PEOPLE, LOOK, TILE_X, TILE_Z, SNOWBALL, BALLS = 0x128, 48, 0x10, 0x64, 0x6C, 118, 19
PLAY, BREAK = 0x02005748, 0x65B
POSITION = 0x70
READY, HELD, STILL, MOST, WATCHED, SLID_BACK, EVERY = 240, 4, 40, 900, 150, 32, 2
# A press, the tile it ends on and the snowballs left.
ROUTE = """U(11,26)19 L(11,26)19 L(10,26)19 L(1,26)19 U(1,26)19 U(1,8)19 U(1,3)19 R(1,3)19 R(5,3)19 D(5,3)19 D(5,11)19
R(5,11)19 R(16,11)18 L(16,11)18 L(7,11)18 D(7,11)18 D(7,14)18 R(7,14)18 R(13,14)17 R(15,14)17 D(15,14)17 D(15,16)17
L(15,16)17 L(9,16)16 L(7,16)16 D(7,16)16 D(7,19)16 L(7,19)16 L(6,19)16 L(4,19)16 D(4,19)16 D(4,22)16 L(4,22)16
L(3,22)16 L(2,22)16 L(1,22)16 U(1,22)16 U(1,8)16 R(1,8)16 R(19,8)11 L(19,8)11 L(4,8)11 D(4,8)11 D(4,22)11 R(4,22)11
R(11,22)11 U(11,22)11 U(11,20)11 U(11,17)11 U(11,13)11 U(11,10)11 U(11,7)11 U(11,5)11 U(11,4)11"""


def warp(nds: Nds, x: int, z: int, facing: int) -> int:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	got = {}

	def on73(addr, size):
		got["field"] = nds.u32(nds.register("r0") + FIELD)
		nds.write(nds.u32(nds.register("r0") + SCRIPT_AT) + 2, words(190, GYM, 0, x, z, facing) + words(2))

	at = sc.handler(nds, 73)
	nds.hook("exec", at, on73)
	nds.hold("a")
	nds.run(HELD)
	nds.hold()
	nds.run(READY - HELD)
	nds.hook("exec", at, None)
	return nds.u32(got["field"] + PLAYER)


def balls(nds: Nds) -> int:
	people = [sc.PLAYER_RECORD + RECORD * k for k in range(1, PEOPLE)]
	return sum(1 for a in people if nds.u32(a) & 1 and nds.u32(a + LOOK) == SNOWBALL)


def press(nds: Nds, key: str, player: int | None = None, count: int = 0) -> list[tuple[int, tuple[int, int]]]:
	"""Holds `key` 4 frames and waits until the player stands: the frames each tile was reached on. With `player`, the
	slide count is set to `count` on the frame the tile first changes."""
	rows = [(0, tile(nds))]
	f = still = 0
	nds.hold(key)
	while still < STILL and f < MOST:
		nds.run(1)
		f += 1
		if f == HELD:
			nds.hold()
		still += 1
		if tile(nds) != rows[-1][1]:
			rows.append((f, tile(nds)))
			still = 0
			if player is not None and len(rows) == 2:
				nds.w32(player + COUNT, count)
	return rows


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	bad = 0
	for count, pace in enumerate((8, 6, 4, 4)):
		player = warp(nds, 5, 8, RIGHT)
		broken = []
		nds.hook("exec", PLAY, lambda a, n: broken.append(1) if nds.register("r0") == BREAK else None)
		rows = press(nds, "right", player, count)
		nds.hook("exec", PLAY, None)
		gaps = sorted({b[0] - a[0] for a, b in zip(rows[2:], rows[3:])})
		want = ((8, 8), BALLS, 0) if count == 0 else ((19, 8), BALLS - 5, 5)
		ok = (rows[-1][1], balls(nds), len(broken)) == want and pace in gaps
		bad += not ok
		print(f"{'ok ' if ok else 'BAD'} count {count}: to {rows[-1][1]}, {balls(nds)} left, {len(broken)} sounds, "
		      f"paces {gaps}", flush=True)
	warp(nds, 14, 12, RIGHT)
	position, seen, frame, last = sc.PLAYER_RECORD + POSITION, None, 0, 0
	nds.hold("right")
	nds.run(HELD)
	nds.hold()
	rows = [(0, tile(nds))]
	while frame < WATCHED:
		nds.run(1)
		frame += 1
		if tile(nds) != rows[-1][1]:
			rows.append((frame, tile(nds)))
		if nds.u32(position) != seen:
			seen, last = nds.u32(position), frame
	slid = last - rows[-1][0]
	ok = rows[-2][1] == (16, 12) and rows[-1][1] == (15, 12) and slid == SLID_BACK - EVERY
	bad += not ok
	print(f"{'ok ' if ok else 'BAD'} rise: {rows}, sliding back {slid}", flush=True)
	warp(nds, 11, 27, UP)
	walked = 0
	for way, x, z, left in re.findall(r"([UDLR])\((\d+),(\d+)\)(\d+)", ROUTE):
		rows = press(nds, KEYS[way])
		if (rows[-1][1], balls(nds)) != ((int(x), int(z)), int(left)):
			print(f"BAD press {walked} {way}: to {rows[-1][1]} with {balls(nds)} left, not ({x}, {z}) with {left}")
			bad += 1
			break
		walked += 1
	print(f"walk: {walked} presses as the engine's, at {tile(nds)}")
	print("all as expected" if bad == 0 else f"{bad} not as expected")
	return bad != 0


if __name__ == "__main__":
	sys.exit(main())
