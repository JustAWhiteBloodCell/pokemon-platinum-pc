#!/usr/bin/env python3
"""Checks the double battle's picture (docs/design/battle-view.md, Double battles) against the game, in the trainer's
double battle of doubles-trainer-interp.dst (the player's two Turtwig against Magnemite, battler 1, and Ralts, battler
3), while the game asks for the left Turtwig's command.

Claims checked:
- The HP boxes are objects of 64 x 64 in pairs, with top lefts (128, 75), (0, -12), (134, 104) and (-6, 17) by
  battler.
- Every pixel the engine's sprites and shadows cover above the message box, but under an HP box (`pt_battle_view --double 387,81,387,280
  --genderless-battler 1 --sprites-only`) equals the game's with only BG0 shown, but in the player's two, which the
  game draws one row lower at this frame (their bob).
- Every pixel of the game's objects (only OBJ shown) in the four boxes above the message box equals the engine's
  picture (the same command without --sprites-only, with --level 6 --message 921), whose boxes are pl_batt_obj
  members 200, 194, 203 and 197 by battler, box 1 over box 3 and box 2 over box 0. Box 0, the asked battler's, bobs;
  at this frame it is at its rest.

Prints one line a claim and exits 1 if any differs. About 20 s, without the JIT.
usage: run.sh tools/harness/view_battle_double.py ROM PICTURE SPRITES
  (PICTURE from pt_battle_view --picture PICTURE --double 387,81,387,280 --genderless-battler 1 --level 6
  --message 921; SPRITES the same with --sprites-only and no --level or --message)
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import message_frame as mf  # noqa: E402
from nds import Nds  # noqa: E402

STATE = Path(__file__).resolve().parents[2] / ".harness/states/doubles-trainer-interp.dst"
FRAMES = 40
MAGENTA = (255, 0, 255)
BOX_AT = {0: (128, 75), 1: (0, -12), 2: (134, 104), 3: (-6, 17)}


def layer(nds, dispcnt, bits):
	for _ in range(4):  # the 3D layer shows only after a few frames drawn in a row
		nds.w32(0x04000000, (dispcnt & ~0x1F00) | bits)
		nds.run(1, render=1)
	return nds.screens()[:256 * 192 * 3]


def main() -> int:
	if len(sys.argv) != 4:
		print(__doc__)
		return 2
	nds = Nds(sys.argv[1], jit=False)
	nds.load(str(STATE))
	nds.run(FRAMES)
	oam = bytes(nds.read(0x07000000, 0x400))
	dispcnt = nds.u32(0x04000000)
	sprites_top = layer(nds, dispcnt, 0x0100)
	objects_top = layer(nds, dispcnt, 0x1000)
	backdrop = nds.u16(0x05000000) & 0x7FFF
	nds.close()
	failed = False

	def check(ok, line):
		nonlocal failed
		print(f"{line}: {'ok' if ok else 'differs'}", flush=True)
		failed |= not ok

	objects = []
	for n in range(128):
		a0, a1, a2 = struct.unpack_from("<3H", oam, 8 * n)
		if (a0 >> 8) & 3 == 2 or a0 >> 14 != 0 or a1 >> 14 != 3:
			continue
		x, y = a1 & 511, a0 & 255
		objects.append((x - 512 if x >= 256 else x, y - 256 if y >= 192 else y, a2 & 1023))
	for battler, (bx, by) in BOX_AT.items():
		pair = [o for o in objects if (o[0], o[1]) in ((bx, by), (bx + 64, by))]
		check(len(pair) == 2, f"box {battler}: two 64 x 64 objects at ({bx}, {by}) and ({bx + 64}, {by})")

	def game(top, x, y):
		return tuple(c >> 3 for c in top[3 * (256 * y + x):3 * (256 * y + x) + 3])

	engine_sprites, engine = mf.read_ppm(sys.argv[3]), mf.read_ppm(sys.argv[2])
	# Not where a box is over a sprite or its shadow in the engine's own picture.
	covered = [(x, y) for (x, y), c in engine_sprites.items() if c != MAGENTA and y < 144 and engine[x, y] == c]
	wrong = [(x, y) for x, y in covered if tuple(c >> 3 for c in engine_sprites[x, y]) != game(sprites_top, x, y)]
	players = [(x, y) for x, y in wrong if x < 128 and y >= 73]
	foes = [p for p in wrong if p not in players]
	lowered = [(x, y) for x, y in players if y + 1 < 192 and tuple(c >> 3 for c in engine_sprites[x, y]) == game(sprites_top, x, y + 1)]
	check(len(covered) > 1000 and not foes and len(lowered) * 10 >= len(players) * 9,
		  f"sprites: {len(covered)} pixels, {len(foes)} of the foes' differ {foes[:4]}; {len(players)} of the player's differ, {len(lowered)} "
		  f"of them equal one row lower")
	back = tuple(((backdrop >> s) & 31) for s in (0, 5, 10))
	for battler, (bx, by) in BOX_AT.items():
		inside = [(x, y) for y in range(max(by, 0), min(by + 64, 144)) for x in range(max(bx, 0), min(bx + 128, 256))
				  if game(objects_top, x, y) != back]
		apart = [(x, y) for x, y in inside if tuple(c >> 3 for c in engine[x, y]) != game(objects_top, x, y)]
		check(len(inside) > 500 and not apart, f"box {battler}: {len(inside)} pixels, {len(apart)} differ {apart[:4]}")
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
