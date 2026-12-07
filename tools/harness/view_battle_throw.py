#!/usr/bin/env python3
"""What the game shows and plays as a ball is thrown in a wild battle (docs/design/battle-view.md, Catching).

	view_battle_throw.py ROM BALL SEED [HP]

From balls-wild-interp.dst (battle_turns.py state): touches Bag, the ball pocket, ball BALL (1 Master to 4 Poké)
and Use, with the battle generator pinned to SEED (hex) and the wild Pokémon's HP set to HP if given; presses
nothing after. Prints, by frame from the throw's line: each battle line fetched (bank handle, entry), each sound
started (0x02005748, sequence) and each shake draw (draw, threshold). Interpreter; about a minute. Prints numbers
only."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from battle_force import BATTLE_RNG, BATTLERS, BATTLER_SIZE  # noqa: E402
from battle_turns import BAG_BUTTON, BALL_AT, BALL_POCKET, BALLS, SHAKE_LR, USE_BUTTON  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

MESSAGE_FETCH = 0x0200B1EC   # r0 the bank's handle, r1 the entry
PLAY_SOUND = 0x02005748      # r0 the sequence
THREW = 857                  # the throw's line, bank 368


def main() -> int:
	if len(sys.argv) not in (4, 5):
		print(__doc__)
		return 2
	rom, ball, seed = sys.argv[1], int(sys.argv[2]), int(sys.argv[3], 16)
	n = Nds(rom, jit=False)
	n.load(ROOT / ".harness" / "states" / BALLS)
	log = []
	n.hook("exec", MESSAGE_FETCH, lambda a, s: log.append((n.frame, "line", n.register("r0"), n.register("r1"))))
	n.hook("exec", PLAY_SOUND, lambda a, s: log.append((n.frame, "sound", n.register("r0"), 0)))
	n.hook("exec", SHAKE_LR - 1, lambda a, s: log.append((n.frame, "shake", n.register("r0"), n.register("r7"))))
	n.run(120)
	if len(sys.argv) == 5:
		n.w16(BATTLERS + BATTLER_SIZE + 0x4C, int(sys.argv[4]))
	n.w32(BATTLE_RNG, seed)
	for x, y in (BAG_BUTTON, BALL_POCKET, BALL_AT[ball], USE_BUTTON):
		n.touch(x, y)
		n.run(8)
		n.touch(None)
		n.run(60)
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
