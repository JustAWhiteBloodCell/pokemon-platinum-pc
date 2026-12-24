"""BAG and RUN in a Battle Tower battle (frontier-scripts.md, The Battle Tower's battle), from the battle
frontier_tower_battle.py starts: at the first command menu BAG is touched and its line dismissed, then RUN and No, then RUN and Yes. Pictures
of both screens go to .harness/work/tower-menu/ to look at; logged: the battlers' HP before and after (no turn is played
by BAG or by No) and 136's result after the forfeit. About 1 min.
usage: run.sh frontier_tower_menu.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import frontier_flow as ff  # noqa: E402
import frontier_tower_battle as tb  # noqa: E402
import script_commands as sc  # noqa: E402
from battle_force import BATTLERS, BATTLER_SIZE  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

OUT = ROOT / ".harness/work/tower-menu"
BAG, RUN, YES, NO = (40, 175), (128, 178), (128, 60), (128, 135)
TO_MENU = 900  # frames from the battlers being set to the first menu, no key held
PRESSES = [("bag", BAG, 240), ("line-gone", RUN, 200), ("run", RUN, 260), ("no", NO, 200), ("run-again", RUN, 260), ("yes", YES, 100)]
MOST_FRAMES, NOT_YET = 3000, 0xFFFF


class MenuNear(Exception):
	pass


def main() -> int:
	at = {k: a for a, k in ff.handlers(Path(sys.argv[1]).read_bytes()).items()}
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	hp = [BATTLERS + side * BATTLER_SIZE + tb.HP for side in range(2)]
	run = nds.run

	def until_battle(frames: int) -> None:
		run(frames)
		if all(nds.u16(a) for a in hp):
			raise MenuNear

	nds.run = until_battle
	try:
		tb.ran(nds, at, tb.SEEDS[0])
	except MenuNear:
		pass
	nds.run = run
	nds.hold()
	nds.run(TO_MENU)
	OUT.mkdir(parents=True, exist_ok=True)
	print("HP at the menu", [nds.u16(a) for a in hp], flush=True)
	for name, (x, y), frames in PRESSES:
		nds.touch(x, y)
		nds.run(6)
		nds.touch(None)
		nds.run(frames, render=1)
		nds.screenshot(OUT / f"{name}.png", "both")
		print(f"{name}: HP {[nds.u16(a) for a in hp]}", flush=True)
	frames = 0
	while nds.u16(sc.variable(tb.OUT)) == NOT_YET and frames < MOST_FRAMES:
		nds.run(1)
		frames += 1
	print(f"136 gave {nds.u16(sc.variable(tb.OUT))} after the forfeit, {frames} frames later")
	return 0


if __name__ == "__main__":
	sys.exit(main())
