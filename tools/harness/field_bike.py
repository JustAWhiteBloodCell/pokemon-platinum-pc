"""The bicycle (field-movement.md, The bicycle), from the house state of script_commands.py: the test-bed script after
73 is rewritten to `190 411 0 105 876 3` (Twinleaf below the house's door, facing right, open ground to the right
and below), then `200 1`, then 2. 200 frames later the keys of the case are held and the player's map object traced
each frame: tile x and z, and the player record's speed level (+0x24).
Checked, each from a fresh load:
- after 200 1 the player record's state word (+0x1C) is 1, the map object's look (+0x10) 0x15, save section 6's
  music override (+0x64) 0x480, and 100 frames on (after the warp's fade) the music 0x480; 200 0 after that gives 0,
  0, an override of 0 and the zone's music, 1004;
- the gear (block 0 + 0x130C, the u16 the player record's +0x38 points at) starts 0; each B press switches it;
- gear 0, right held: a tile every 6 frames, the level 2 while moving; let go, it stops at the tile's end, level 0;
- gear 1, right held: the first tile 12 frames after the level turns 1, then tiles 8, 6, then 4 frames apart, the
  level going 2, 3; let go at the top, a tile in 6 and one in 8, the level down a step each, then standing at 0;
- gear 1, let go for 10 frames at the top and held again: after the 6 and the 8, on from level 1, tiles 8, 6, then 4
  apart;
- in either gear, down held after right while moving: the next tile is below at the same pace, no turn;
- from standing, right held after waiting 1-4 frames: the first tile comes 16 or 17 frames on foot, 6 or 7 in gear 0
  and 12 or 13 in gear 1 by the wait's parity, the same parity a frame later for all three (the pad is read every
  other frame, field-movement.md, Timings).
About 2 min. usage: run.sh field_bike.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

ON, OFF = bytes([0xC8, 0x00, 0x01]), bytes([0xC8, 0x00, 0x00])  # 200 and its byte
GEAR, OVERRIDE = 0x0227E1B0 + 0x130C, 0x0227E1B0 + 0x1280 + 0x64
MUSIC = 0x021BEB04
FIELD_SYSTEM, PLAYER, MAP_OBJECT = 0x80, 0x3C, 0x30  # context -> field system -> player record -> map object
STATE, SPEED, GEAR_AT = 0x1C, 0x24, 0x38  # in the player record
LOOK, TILE_X, TILE_Z = 0x10, 0x58, 0x60  # in the map object
BIKE_MUSIC, BIKE_LOOK, TWINLEAF_MUSIC = 0x480, 0x15, 1004


def ride(nds: Nds, tail: bytes = b"") -> tuple[int, int]:
	"""On the bike in Twinleaf; returns the player record and map object."""
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	got = {}

	def on73(addr, size):
		got["fs"] = nds.u32(nds.register("r0") + FIELD_SYSTEM)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, 411, 0, 105, 876, 3) + ON + tail + words(2))

	start = sc.handler(nds, 73)
	nds.hook("exec", start, on73)
	nds.hold("a")
	for f in range(200):
		if f == 4:
			nds.hold()
		nds.run(1)
	nds.hook("exec", start, None)
	player = nds.u32(got["fs"] + PLAYER)
	return player, nds.u32(player + MAP_OBJECT)


def shift(nds: Nds) -> None:
	nds.hold("b")
	nds.run(2)
	nds.hold()
	nds.run(10)


def trace(nds: Nds, player: int, obj: int, plan: list[tuple[tuple[str, ...], int]]) -> list[tuple[int, int, int, int]]:
	"""(frame, x, z, level) whenever one changes, frames counted from the first key held."""
	rows, last, frame = [], None, 0
	for keys, frames in plan:
		nds.hold(*keys)
		for _ in range(frames):
			nds.run(1)
			frame += 1
			row = (nds.u32(obj + TILE_X), nds.u32(obj + TILE_Z), nds.u32(player + SPEED))
			if row != last:
				rows.append((frame, *row))
				last = row
	nds.hold()
	return rows


def settled(nds: Nds, player: int, obj: int) -> tuple[int, int, int, int]:
	"""State word, look, music override and, 100 frames on, the music."""
	got = (nds.u32(player + STATE), nds.u32(obj + LOOK), nds.u16(OVERRIDE))
	nds.run(100)
	return (*got, nds.u16(MUSIC))


def gaps(rows: list[tuple[int, int, int, int]]) -> list[int]:
	"""Frames between tile changes."""
	moves = [r[0] for i, r in enumerate(rows) if i and r[1:3] != rows[i - 1][1:3]]
	return [b - a for a, b in zip(moves, moves[1:])]


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	failed = 0

	def check(name: str, ok: bool, got) -> None:
		nonlocal failed
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {got}", flush=True)

	on = settled(nds, *ride(nds))
	check("200 1: state 1, look 0x15, bike music", on == (1, BIKE_LOOK, BIKE_MUSIC, BIKE_MUSIC), on)
	off = settled(nds, *ride(nds, OFF))
	check("then 200 0: state 0, look 0, zone music", off == (0, 0, 0, TWINLEAF_MUSIC), off)
	player, obj = ride(nds)
	switched = [nds.u16(GEAR), nds.u32(player + GEAR_AT) == GEAR]
	shift(nds)
	switched.append(nds.u16(GEAR))
	shift(nds)
	switched.append(nds.u16(GEAR))
	check("B switches the gear", switched == [0, True, 1, 0], switched)

	player, obj = ride(nds)
	rows = trace(nds, player, obj, [(("right",), 60), ((), 20)])
	steady = gaps(rows)
	check("gear 0: 6 frames a tile, level 2, stops at once", set(steady) <= {5, 6, 7} and sum(steady) == 6 * len(steady)
	      and {r[3] for r in rows[:-1]} == {2} and rows[-1][3] == 0, rows)
	player, obj = ride(nds)
	shift(nds)
	rows = trace(nds, player, obj, [(("right",), 60), ((), 30)])
	fast = gaps(rows)
	levels = [r[3] for i, r in enumerate(rows) if i == 0 or r[3] != rows[i - 1][3]]
	first = next(r[0] for r in rows if r[1] != rows[0][1]) - next(r[0] for r in rows if r[3] == 1)
	check("gear 1: 12, 8, 6, then 4; let go 6 and 8", first == 11 and fast[:2] == [8, 6] and fast[-2:] == [6, 8] and
	      sum(fast[2:-2]) == 4 * len(fast[2:-2]) and levels == [0, 1, 2, 3, 2, 1, 0], (first, fast, levels))
	player, obj = ride(nds)
	shift(nds)
	rows = trace(nds, player, obj, [(("right",), 30), ((), 10), (("right",), 30), ((), 30)])
	again = gaps(rows)
	check("gear 1 held again while rolling: on from level 1", again[:5] == [8, 6, 4, 6, 8] and again[5:7] == [8, 6]
	      and sum(again[7:-2]) == 4 * len(again[7:-2]), again)
	for gear in (0, 1):
		player, obj = ride(nds)
		if gear:
			shift(nds)
		rows = trace(nds, player, obj, [(("right",), 30), (("down",), 30), ((), 30)])
		turned = [i for i, r in enumerate(rows) if i and r[2] != rows[i - 1][2]]
		pace = gaps(rows)
		check(f"gear {gear}: down while moving, no turn", bool(turned) and rows[turned[0]][1] == rows[turned[0] - 1][1]
		      and max(pace) <= (7 if gear == 0 else 8), pace)
	firsts = []
	for wait in range(1, 5):
		for tail, gear in ((OFF, 0), (b"", 0), (b"", 1)):
			player, obj = ride(nds, tail)
			if gear:
				shift(nds)
			nds.run(wait)
			rows = trace(nds, player, obj, [(("right",), 20)])
			firsts.append(next(r[0] for r in rows if r[1] != rows[0][1]))
	check("from standing, by the parity of the press: 16/17 on foot, 6/7 in gear 0, 12/13 in gear 1",
	      firsts == [16, 6, 12, 17, 7, 13] * 2, firsts)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
