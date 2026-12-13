"""The Cycling Road's slope pull (script-commands/200-299.md, Command 201; field-movement.md, The bicycle), from the
house state of script_commands.py: the test-bed script after 73 is rewritten to `190 350 0 X Z 0` onto a slope tile
(behaviour 0x71) of Route 206, then `200 1` for the bike and, in the cases that ask for it, `201 1`, then 2. 200 frames
later no key is held for 200 frames and the map object's tile is traced. Checked, each from a fresh load:
- on the bike with 201's bit: the player rolls down (z + 1) a tile at a time, facing down;
- on the bike without the bit: the player stays;
- ridden on from (299, 590), down held 40 frames: the player object's bit 0x10000000 is set from the bridge's end
  (0x70, z 593) on; after the keys are let go, the bike goes on down, facing down, from z 597 to 609 in 48 frames,
  4 frames a tile (the tile word changes a frame early or late now and then). In the lanes x 303 and 306 a trainer's
  sight starts script 3928 at z 601 and the pull stops there;
- Y with the Bicycle registered (field_bicycle.py), on the bike in Twinleaf after `201 1`: the Bicycle's check runs
  (0x02068948) and then its refusal (0x020692E4), and the player stays on the bike (state 1).
About 1 min. usage: run.sh field_slope_pull.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_bicycle as fb  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

BIKE = bytes([0xC8, 0x00, 0x01])  # 200 and its byte
SLOPE = bytes([0xC9, 0x00, 0x01])  # 201 and its byte
FIELD_SYSTEM, PLAYER, MAP_OBJECT, TILE_X, TILE_Z, FACING = 0x80, 0x3C, 0x30, 0x58, 0x60, 0x28
ROAD, AT, UP, READY, FREE = 350, (302, 620), 0, 200, 200
RAISED, DOWN, START, HELD = 0x10000000, 1, (299, 590), 40
BRIDGE_END, PULL_FRAMES, ON_BIKE, LAST_PULLED = 593, 4, 1, 609
AVATAR, SLOPE_BIT, PRINTED = 0x022A6438, 0x8, 150


def run(nds: Nds, bike: bool, bit: bool, tile: tuple[int, int] = AT, held: int = 0) -> list[tuple[int, int, int, int]]:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	got = {}

	def on73(addr, size):
		got["fs"] = nds.u32(nds.register("r0") + FIELD_SYSTEM)
		script = words(190, ROAD, 0, *tile, DOWN if held else UP) + (BIKE if bike else b"") + (SLOPE if bit else b"") + words(2)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, script)

	at = sc.handler(nds, 73)
	nds.hook("exec", at, on73)
	nds.hold("a")
	for f in range(READY):
		if f == 4:
			nds.hold()
		nds.run(1)
	nds.hook("exec", at, None)
	obj = nds.u32(nds.u32(got["fs"] + PLAYER) + MAP_OBJECT)
	rows, last = [], None
	for f in range(held + FREE):
		nds.hold("down") if f < held else nds.hold()
		nds.run(1)
		row = (nds.u32(obj + TILE_X), nds.u32(obj + TILE_Z), nds.u8(obj + FACING))
		if row != last:
			rows.append((f, *row, nds.u32(obj) & RAISED != 0))
			last = row
	return rows


def refusal(nds: Nds) -> tuple[list[str], int]:
	"""Y on the bike in Twinleaf with 201's bit (the avatar word's bit 0x8, as script_cycling.py reads it, written
	here): the routines run, and the player's state after."""
	got = fb.ready(nds, fb.BICYCLE, outside=True)
	fb.press(nds, "y")
	nds.w32(AVATAR, nds.u32(AVATAR) | SLOPE_BIT)
	got["calls"].clear()
	fb.press(nds, "y", then=PRINTED)
	return got["calls"], nds.u32(got["player"] + fb.STATE)


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	pulled, bike, walk = run(nds, True, True), run(nds, True, False), run(nds, False, True)
	ridden = run(nds, True, True, START, HELD)
	for name, rows in (("pulled", pulled), ("bike, no bit", bike), ("walking, bit", walk), ("ridden", ridden)):
		print(name, rows[:24], flush=True)
	after = [r for r in ridden if r[0] >= HELD and r[2] <= LAST_PULLED]
	refused = refusal(nds)
	nds.close()
	print("refused", refused, flush=True)
	checks = {
		"warped onto the road: no pull, on the bike or not, with or without the bit": all(
			len(rows) == 1 and rows[0][1:3] == AT for rows in (pulled, bike, walk)),
		"ridden on: the bit from the bridge's end on": all(r[4] == (r[2] >= BRIDGE_END) for r in ridden),
		"ridden on, keys let go: down a tile every 4 frames, facing down": len(after) == LAST_PULLED - after[0][2] + 1
		and after[-1][0] - after[0][0] == PULL_FRAMES * (len(after) - 1)
		and all(r[1] == START[0] and r[3] == DOWN for r in after),
		"Y on the bike with the bit: the check, the refusal, still on the bike": refused == (["check", "refusal"], ON_BIKE),
	}
	failed = 0
	for name, ok in checks.items():
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}", flush=True)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
