"""Slopes (field-movement.md, Slopes), from the house state of script_commands.py: the test-bed script after 73 is
rewritten to `190 ZONE 0 X Z FACING` near a slope (0xD9 above 0xDA, one tile wide), with `200 1` after it for the
bike, then 2; for gear 1, B is pressed 2 frames. 200 frames later the keys of the case are held, and the map object's
tile z (which changes as a step ends), facing (+0x28) and the player record's speed level (+0x24) traced, with the
sound routine (0x02005748) hooked.
Checked, each from a fresh load:
- walking up onto zone 356's slope ((553, 679)-(553, 680)) from 682: a tile each 16 frames to 0xDA, then back down a
  tile in 32 frames still facing up, with sound 0x654 as the slide begins, and again;
- the bike in gear 0, up: 6 frames a tile to 0xDA, then the same slide, the level 0 as it begins;
- walking down onto it from 677: 16 frames a tile to 0xD9, then 4 frames a tile over 0xDA and off it, a 0x654 as each
  of the two begins, then 16 again;
- zone 353's slope ((306, 718)-(306, 719)), the bike in gear 1 from 725: at level 3 it climbs both tiles at the top
  level's pace (4 to 6 frames a tile, the frames slipping) and rides on, with a 0x654 on each;
- the same from 721, reaching 0xDA at level 2: the slide (33 frames, a frame slipping), the level 0;
- from 725 with up let go 30 frames in: the bike rolls onto 0xDA at level 1 and slides.
About 2 min. usage: run.sh field_slopes.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

ON = bytes([0xC8, 0x00, 0x01])  # 200 and its byte
PLAY = 0x02005748  # the sound routine; r0 the sound
FIELD_SYSTEM, PLAYER, MAP_OBJECT, SPEED, TILE_X, TILE_Z, FACING = 0x80, 0x3C, 0x30, 0x24, 0x58, 0x60, 0x28
UP, DOWN = 0, 1
SLOPE_SOUND = 0x654
WALK, STEADY, SLIDE, CARRIED = 16, 6, 32, 4
TOP_PACE = {4, 5, 6}  # the top level's frames a tile, as the game's frames slip
COLUMN, TOP, BOTTOM = (356, 553), 679, 680  # zone 356's slope, x and its two tiles' z
LONG, LONG_TOP = (353, 306), 718


def start(nds: Nds, zone: int, x: int, z: int, facing: int, bike: bool, fast: bool = False) -> tuple[int, int]:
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
	if fast:
		nds.hold("b")
		nds.run(2)
		nds.hold()
		nds.run(10)
	player = nds.u32(got["fs"] + PLAYER)
	return player, nds.u32(player + MAP_OBJECT)


def trace(nds: Nds, player: int, obj: int, plan) -> tuple[list[tuple[int, int, int, int]], list[tuple[int, int]]]:
	"""(frame, z, facing, level) whenever one changes, and the sounds as (frame, sound)."""
	rows, sounds, last, frame = [], [], None, 0

	def heard(a, n):
		sounds.append((frame, nds.register("r0")))

	nds.hook("exec", PLAY, heard)
	for keys, frames in plan:
		nds.hold(*keys)
		for _ in range(frames):
			nds.run(1)
			row = (nds.u32(obj + TILE_Z), nds.u8(obj + FACING), nds.u8(player + SPEED))
			if row != last:
				rows.append((frame, *row))
				last = row
			frame += 1
	nds.hold()
	nds.hook("exec", PLAY, None)
	return rows, sounds


def arrivals(rows) -> list[tuple[int, int]]:
	"""(frame, z) as each step ends."""
	return [(r[0], r[1]) for i, r in enumerate(rows) if i == 0 or r[1] != rows[i - 1][1]]


def gaps(moves) -> list[int]:
	return [b[0] - a[0] for a, b in zip(moves, moves[1:])]


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	failed = 0

	def check(name: str, ok: bool, got) -> None:
		nonlocal failed
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

	zone, x = COLUMN
	player, obj = start(nds, zone, x, BOTTOM + 2, UP, False)
	rows, sounds = trace(nds, player, obj, [(("up",), 120)])
	moves = arrivals(rows)
	check("walking up: 16, 16 onto 0xDA, slid back in 32, again", [m[1] for m in moves[:5]] ==
	      [BOTTOM + 2, BOTTOM + 1, BOTTOM, BOTTOM + 1, BOTTOM] and gaps(moves)[:4] == [WALK, WALK, SLIDE, WALK]
	      and {r[2] for r in rows} == {UP} and [s for _, s in sounds] == [SLOPE_SOUND] * 2, (moves, sounds))
	player, obj = start(nds, zone, x, BOTTOM + 2, UP, True)
	rows, sounds = trace(nds, player, obj, [(("up",), 60)])
	moves = arrivals(rows)
	slid = next(r for r in rows if r[0] > moves[2][0])
	check("gear 0 up: 6, 6, slid back in 32, the level 0", gaps(moves)[:3] == [STEADY, STEADY, SLIDE]
	      and slid[3] == 0 and sounds[0][1] == SLOPE_SOUND, (moves, rows, sounds))
	player, obj = start(nds, zone, x, TOP - 2, DOWN, False)
	rows, sounds = trace(nds, player, obj, [(("down",), 60)])
	moves = arrivals(rows)
	check("walking down: 16, 16 onto 0xD9, carried 4 and 4, then 16", gaps(moves)[:5] ==
	      [WALK, WALK, CARRIED, CARRIED, WALK] and [s for _, s in sounds][:2] == [SLOPE_SOUND] * 2, (moves, sounds))
	zone, x = LONG
	player, obj = start(nds, zone, x, LONG_TOP + 7, UP, True, fast=True)
	rows, sounds = trace(nds, player, obj, [(("up",), 70)])
	moves = arrivals(rows)
	over = [g for m, g in zip(moves[1:], gaps(moves)) if LONG_TOP - 1 <= m[1] <= LONG_TOP + 1]
	check("gear 1 from 725: climbs at level 3", moves[-1][1] < LONG_TOP - 3 and set(over) <= TOP_PACE
	      and rows[-1][3] == 3 and [s for _, s in sounds] == [SLOPE_SOUND] * 2, (moves, sounds))
	player, obj = start(nds, zone, x, LONG_TOP + 3, UP, True, fast=True)
	rows, sounds = trace(nds, player, obj, [(("up",), 60)])
	moves = arrivals(rows)
	at = next(r for r in rows if r[1] == LONG_TOP + 1)
	check("gear 1 from 721: level 2 on 0xDA, slides", at[3] == 2 and moves[3][1] == LONG_TOP + 2
	      and gaps(moves)[2] in {SLIDE, SLIDE + 1}, (moves, rows))
	player, obj = start(nds, zone, x, LONG_TOP + 7, UP, True, fast=True)
	rows, sounds = trace(nds, player, obj, [(("up",), 30), ((), 60)])
	moves = arrivals(rows)
	check("gear 1 let go: rolls onto 0xDA, slides", min(m[1] for m in moves) == LONG_TOP + 1
	      and moves[-1][1] == LONG_TOP + 2 and sounds and sounds[0][1] == SLOPE_SOUND, (moves, sounds))
	return failed


if __name__ == "__main__":
	sys.exit(1 if main() else 0)
