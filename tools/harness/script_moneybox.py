"""Commands 114, 115 and 116, the money box (script-commands/100-199.md, Commands 114, 115 and 116), from the house state of
script_commands.py: the test-bed script after 73 is rewritten to the case's commands, a cry and 2, and 12 frames
later the top screen's BG3 map and the window's tiles are read.
Checked, each from a fresh load:
- with no 114, BG3 is empty where the box goes;
- `114 20 1` puts the box's 10 x 4 tiles at (20, 1), numbered from 1 in palette 13, in a frame of palette 11 whose
  tiles start at 0x3D9, one tile out all round;
- `114 0x8004 0x8005` with 21 and 3 in the variables puts it at (21, 3);
- `114 20 1` then 115 leaves BG3 empty;
- the frame's nine tiles are those 705's SAVE info window uses, in the same palette;
- the money written after 114 drew changes nothing until 116, and after 116 the box's tiles are those 114 draws with
  that money from the start.
About 1 min. usage: run.sh script_moneybox.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

MONEY = 0x0227E1B0 + 0x7C  # save block 0's money (saves.md)
DISPCNT, BG3CNT, VRAM_A = 0x04000000, 0x0400000E, 0x06000000
COLUMNS, ROWS, BOX_PALETTE, FRAME_PALETTE, FRAME_FIRST = 10, 4, 13, 11, 0x3D9
TILE_BYTES = 32  # 4 bits a pixel
SET, CRY, END, OPEN, CLOSE, REDRAW, SAVE_INFO = 40, 76, 2, 114, 115, 116, 705
RICH = 123456


def bg3(nds: Nds) -> tuple[int, int]:
	"""The top screen's BG3 map and characters, from its control register and DISPCNT's bases."""
	disp, cnt = nds.u32(DISPCNT), nds.u16(BG3CNT)
	maps = VRAM_A + ((disp >> 27) & 7) * 0x10000 + ((cnt >> 8) & 0x1F) * 0x800
	chars = VRAM_A + ((disp >> 24) & 7) * 0x10000 + ((cnt >> 2) & 0xF) * 0x4000
	return maps, chars


def ran(nds: Nds, script: bytes, money_at: int | None = None) -> tuple[list[list[int]], bytes]:
	"""The BG3 map's 32 x 12 top rows and the box's tiles 1-40, 12 frames after the script; `money_at` is a handler
	at whose start the money is set to RICH (73 for before the box)."""
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	start = sc.handler(nds, 73)

	def on73(addr, size):
		nds.write(nds.u32(nds.register("r0") + 8) + 2, script)
		if money_at == start:
			nds.w32(MONEY, RICH)

	hooks = {start: on73}
	if money_at is not None and money_at != start:
		hooks[money_at] = lambda a, n: nds.w32(MONEY, RICH)
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	nds.hold("a")
	for f in range(12):
		if f == 4:
			nds.hold()
		nds.run(1)
	for a in hooks:
		nds.hook("exec", a, None)
	maps, chars = bg3(nds)
	rows = [[nds.u16(maps + 2 * (32 * y + x)) for x in range(32)] for y in range(12)]
	return rows, nds.read(chars + TILE_BYTES, TILE_BYTES * COLUMNS * ROWS)


def box_at(rows: list[list[int]], x: int, y: int) -> bool:
	"""The box's tiles at (x, y) in palette 13 numbered from 1, its frame round it in palette 11, nothing else."""
	want = {}
	for r in range(ROWS):
		for c in range(COLUMNS):
			want[x + c, y + r] = BOX_PALETTE << 12 | (1 + COLUMNS * r + c)
	for r in range(-1, ROWS + 1):
		for c in range(-1, COLUMNS + 1):
			if (x + c, y + r) not in want:
				want[x + c, y + r] = -1  # a frame tile
	for (cx, cy), tile in want.items():
		got = rows[cy][cx]
		if tile == -1 and (got >> 12 != FRAME_PALETTE or not FRAME_FIRST <= got & 0x3FF < FRAME_FIRST + 9):
			return False
		if tile != -1 and got != tile:
			return False
	return sum(1 for row in rows for t in row if t) == len(want)


def frame_tiles(rows: list[list[int]]) -> set[int]:
	return {t for row in rows for t in row if t >> 12 == FRAME_PALETTE}


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	failed = 0

	def check(name: str, ok: bool) -> None:
		nonlocal failed
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}", flush=True)

	marker = words(CRY, 1, 0, END)
	empty, _ = ran(nds, marker)
	check("no 114: BG3 empty", not any(t for row in empty for t in row))
	opened, plain = ran(nds, words(OPEN, 20, 1) + marker)
	check("114 20 1: the box at (20, 1)", box_at(opened, 20, 1))
	moved, _ = ran(nds, words(SET, 0x8004, 21, SET, 0x8005, 3, OPEN, 0x8004, 0x8005) + marker)
	check("114 with 21 and 3 in variables: the box at (21, 3)", box_at(moved, 21, 3))
	closed, _ = ran(nds, words(OPEN, 20, 1, CLOSE) + marker)
	check("114 then 115: BG3 empty", not any(t for row in closed for t in row))
	info, _ = ran(nds, words(SAVE_INFO) + marker)
	check("the frame's tiles are 705's", frame_tiles(info) == frame_tiles(opened) and len(frame_tiles(opened)) == 8)
	_, unchanged = ran(nds, words(OPEN, 20, 1) + marker, money_at=sc.CRY)
	_, redrawn = ran(nds, words(OPEN, 20, 1, REDRAW) + marker, money_at=sc.handler(nds, REDRAW))
	_, rich = ran(nds, words(OPEN, 20, 1) + marker, money_at=sc.handler(nds, 73))
	check("money set after 114: tiles as before", unchanged == plain)
	check("then 116: tiles as 114 draws with that money", redrawn == rich and rich != plain)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
