#!/usr/bin/env python3
"""What the game shows and plays as a ball is thrown in a wild battle (docs/design/battle-view.md, Catching).

	view_battle_throw.py ROM BALL SEED [HP] [--places]

From balls-wild-interp.dst (battle_turns.py state): touches Bag, the ball pocket, ball BALL (1 Master to 4 Poké)
and Use, with the battle generator pinned to SEED (hex) and the wild Pokémon's HP set to HP if given; presses
nothing after. Prints, by frame from the throw's line: each battle line fetched (bank handle, entry), each sound
started (0x02005748, sequence), each cry asked for (0x02005844, its second argument) and each shake draw (draw,
threshold). --places prints instead, by frame from the throw's sound, each change of the ball's sprite: its left and
top, its tile, its matrix's first row and its palette's third colour. Interpreter; about a minute. Prints numbers only."""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_force import BATTLE_RNG, BATTLERS, BATTLER_SIZE  # noqa: E402
from battle_turns import BAG_BUTTON, BALL_AT, BALL_POCKET, BALLS, SHAKE_LR, USE_BUTTON  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

MESSAGE_FETCH = 0x0200B1EC   # r0 the bank's handle, r1 the entry
PLAY_SOUND = 0x02005748      # r0 the sequence
CRY = 0x02005844
THREW = 857                  # the throw's line, bank 368
THROW_SOUND = 0x70A
OAM, OBJECT_COLORS = 0x07000000, 0x05000200
BALL_TILES = range(141, 192)  # the ball's tiles in this battle; nothing else turned uses them


def ball(n):
	"""The turned sprite whose tiles are the ball's, or None."""
	oam = bytes(n.read(OAM, 0x400))
	for k in range(128):
		a0, a1, a2 = struct.unpack_from("<3H", oam, 8 * k)
		if a0 & 0x100 and a2 & 0x3FF in BALL_TILES:
			matrix = 32 * (a1 >> 9 & 31)
			left = (a1 & 511) - (512 if a1 & 256 else 0)
			turn = tuple(struct.unpack_from("<h", oam, matrix + 6 + 8 * j)[0] for j in (0, 1))
			return left, a0 & 255, a2 & 0x3FF, turn, hex(n.u16(OBJECT_COLORS + 32 * (a2 >> 12) + 6))
	return None


def main() -> int:
	places = "--places" in sys.argv
	if places:
		sys.argv.remove("--places")
	if len(sys.argv) not in (4, 5):
		print(__doc__)
		return 2
	rom, item, seed = sys.argv[1], int(sys.argv[2]), int(sys.argv[3], 16)
	n = Nds(rom, jit=False)
	n.load(ROOT / ".harness" / "states" / BALLS)
	log = []
	n.hook("exec", MESSAGE_FETCH, lambda a, s: log.append((n.frame, "line", n.register("r0"), n.register("r1"))))
	n.hook("exec", PLAY_SOUND, lambda a, s: log.append((n.frame, "sound", n.register("r0"), 0)))
	n.hook("exec", CRY, lambda a, s: log.append((n.frame, "cry", n.register("r0"), n.register("r1"))))
	n.hook("exec", SHAKE_LR - 1, lambda a, s: log.append((n.frame, "shake", n.register("r0"), n.register("r7"))))
	n.run(120)
	if len(sys.argv) == 5:
		n.w16(BATTLERS + BATTLER_SIZE + 0x4C, int(sys.argv[4]))
	n.w32(BATTLE_RNG, seed)
	for x, y in (BAG_BUTTON, BALL_POCKET, BALL_AT[item], USE_BUTTON):
		n.touch(x, y)
		n.run(8)
		n.touch(None)
		n.run(60)
	if places:
		thrown = lambda: next((f for f, kind, a, _ in log if kind == "sound" and a == THROW_SOUND), None)  # noqa: E731
		seen = None
		for _ in range(800):
			n.run(1)
			now = ball(n)
			if now != seen and thrown() is not None:
				print(n.frame - 1 - thrown(), *(now or ("gone",)))  # the run just ended drew it
			seen = now
		return 0
	n.run(1500)
	start = next((f for f, kind, _, entry in log if kind == "line" and entry == THREW), None)
	if start is None:
		print("no throw line seen")
		return 1
	for f, kind, a, b in log:
		if f >= start:
			print(f - start, kind, f"{a:#x}", f"{b:#x}" if kind == "shake" else b)
	return 0


if __name__ == "__main__":
	sys.exit(main())
