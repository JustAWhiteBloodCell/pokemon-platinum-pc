#!/usr/bin/env python3
"""Checks the battle picture's background and sprites (docs/design/battle-view.md) against the game, in the wild battle
of wild-jit.dst (the player's Turtwig against a Starly) and the rival's of battle-jit.dst (against a Chimchar), each
while the game asks for the player's command. Its BG3 is read from VRAM (bank A as main BG: screen at 0x3000, 8-bit
tiles at 0x10000), and BG1's (4-bit tiles at 0x4000); the picture is taken with only BG0 (the 3D layer the Pokémon are
drawn on), BG1 (the message box), BG3 and the objects (the HP boxes) shown.

Claims checked, for the battle named (one a run: the emulator opens once a process):
- BG3's screen is pl_batt_bg member 2; its colours 0-111 are member 0xAC (background 0 by day); its tiles are member
  3's but for those under the two platforms.
- BG1's tiles 1-18, the message box's frame, are pl_winframe member 2's 18 tiles with colour 0 written as colour 10;
  BG palette 10's colours 1-15 are member 25's, and palette 11's colours 0-11 are pl_font member 7's.
- Every pixel the engine's sprites cover above the box (rows 0-143), from `pt_battle_view --sprites-only`, equals the
  game's at 5 bits a colour:
  the sprite members species x 6 + 0 (back) and + 3 (front, male or genderless), frame 0, at (24, 73) and (152, 11),
  each lowered by its height less its rise (poke_yofs.narc).
- The engine's whole picture (`pt_battle_view --kind 2 --message 921`, platforms included: pl_batt_obj members 127
  and 130 with cells 0x80 and 0x83 and colours member 1, their cells' origins at (64, 136) and (192, 88); the box with
  "What will TURTWIG do?", the field's box with its clear pixels in frame colour 10; the HP boxes with name, male
  sign, level, full HP bar, the player's HP numbers and EXP bar; the EXP given is not read from the game but chosen to
  fill the 42 and 0 pixels its bar shows, and the other side's HP is any full value) differs from the game's only in
  the shadow under the other side's Pokémon: fewer than 200 pixels of one colour, rows 80-95, x 160-223.

Prints one line a claim and exits 1 if any differs. About 40 s, without the JIT.
usage: run.sh tools/harness/view_battle_picture.py ROM wild|rival PICTURE SPRITES
  (PICTURE from pt_battle_view --player 387 --kind 2 --enemy 396 --message 921 --box 0,6,23,23,7,16 --box 1,3,15,15
  for wild, --kind 0 --enemy 390 --message 921 --box 0,5,21,21,0,16 --box 1,5,20,20 for rival; SPRITES the same with
  --sprites-only and no --message or --box)
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import message_frame as mf  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from nds import Nds  # noqa: E402

STATES = Path(__file__).resolve().parents[2] / ".harness/states"
# Frames at which the player's sprite is at the top of its bob (rows 80-82, about 36 frames a cycle).
CASES = {"wild": ("wild-jit.dst", 896), "rival": ("battle-jit.dst", 1222)}
MAGENTA = (255, 0, 255)


def shot(rom, state, frames):
	"""The main screen with BG0, BG1, BG3 and the objects alone, BG3's screen and tiles, BG1's tiles, and the BG colours, while the
	command is asked."""
	nds = Nds(rom, jit=False)
	nds.load(str(STATES / state))
	nds.run(frames)
	vram = bytes(nds.region("vram"))
	bank_a = vram[:0x20000]
	colors = [nds.u16(0x05000000 + 2 * i) for i in range(256)]
	dispcnt = nds.u32(0x04000000)
	for _ in range(4):  # the 3D layer shows only after a few frames drawn in a row
		nds.w32(0x04000000, (dispcnt & ~0x1F00) | 0x1B00)
		nds.run(1, render=1)
	top = nds.screens()[:256 * 192 * 3]
	nds.close()
	return top, bank_a[0x3000:0x4000], bank_a[0x10000:0x20000], bank_a[0x4000:0x4000 + 32 * 19], colors


def main() -> int:
	if len(sys.argv) != 5 or sys.argv[2] not in CASES:
		print(__doc__)
		return 2
	rom = Rom(Path(sys.argv[1]).read_bytes())
	ids = {p: i for i, p in rom.names.items()}
	bg = Narc(rom.file(ids["battle/graphic/pl_batt_bg.narc"]))
	screen2 = mf.member(bg, 2)[0x24:0x24 + 0x1000]
	tiles3 = mf.g2d_data(mf.member(bg, 3), b"RAHC")
	colors172 = list(struct.unpack_from("<256H", mf.g2d_data(mf.member(bg, 0xAC), b"TTLP")))
	winframe = Narc(rom.file(ids["graphic/pl_winframe.narc"]))
	frame = mf.g2d_data(mf.member(winframe, 2), b"RAHC")[:32 * 18]
	frame_colors = list(struct.unpack_from("<16H", mf.g2d_data(mf.member(winframe, 25), b"TTLP")))
	font = Narc(rom.file(ids["graphic/pl_font.narc"]))
	window_colors = list(struct.unpack_from("<16H", mf.g2d_data(mf.member(font, 7), b"TTLP")))
	filled = bytes((10 if b & 15 == 0 else b & 15) | (10 if b >> 4 == 0 else b >> 4) << 4 for b in frame)
	failed = False

	def check(ok, line):
		nonlocal failed
		print(f"{line}: {'ok' if ok else 'differs'}", flush=True)
		failed |= not ok

	for name in sys.argv[2:3]:
		state, frames = CASES[name]
		top, screen, tiles, box_tiles, colors = shot(sys.argv[1], state, frames)
		full, sprites = mf.read_ppm(sys.argv[3]), mf.read_ppm(sys.argv[4])
		used = {struct.unpack_from("<H", screen, 2 * (32 * r + c))[0] & 0x3FF for r in range(24) for c in range(32)}
		differ = sorted(t for t in used if tiles[64 * t:64 * t + 64] != tiles3[64 * t:64 * t + 64])
		check(screen == screen2 and [c & 0x7FFF for c in colors[:112]] == [c & 0x7FFF for c in colors172[:112]],
			  f"{name}: BG3's screen is member 2, colours 0-111 member 0xAC; {len(used) - len(differ)} of {len(used)} "
			  f"tiles shown are member 3's, the rest under the platforms")
		check(box_tiles[32:] == filled and [c & 0x7FFF for c in colors[161:176]] == frame_colors[1:]
			  and [c & 0x7FFF for c in colors[176:188]] == window_colors[:12],
			  f"{name}: BG1's frame tiles are pl_winframe member 2's, colour 0 as 10; palette 10 is member 25 but its colour 0, "
			  f"palette 11 pl_font member 7")
		game = lambda x, y: tuple(c >> 3 for c in top[3 * (256 * y + x):3 * (256 * y + x) + 3])
		covered = [(x, y) for (x, y), c in sprites.items() if c != MAGENTA and y < 144]
		wrong = [(x, y) for x, y in covered if tuple(c >> 3 for c in sprites[x, y]) != game(x, y)]
		check(len(covered) > 1000 and not wrong,
			  f"{name}: the engine's sprites against the game's: {len(covered)} pixels, {len(wrong)} differ {wrong[:4]}")
		apart = [(x, y) for (x, y), c in full.items() if tuple(v >> 3 for v in c) != game(x, y)]
		rows = sorted({y for _, y in apart})
		shades = {game(*p) for p in apart}
		check(len(apart) < 200 and all(80 <= y <= 95 and 160 <= x < 224 for x, y in apart) and len(shades) == 1,
			  f"{name}: the whole picture differs in {len(apart)} pixels, all of one colour {shades} in rows "
			  f"{rows[:1]}-{rows[-1:]} under the other side's Pokémon: its shadow, not drawn")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
