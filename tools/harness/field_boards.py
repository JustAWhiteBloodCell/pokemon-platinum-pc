"""Signboards read without A (talking.md, Signboards), from the house state of script_commands.py: the test-bed script
after 73 is rewritten to `190 ZONE 0 X Z FACING`. 240 frames later each case's keys are held, and the calls of the
script starter (0x0203E880, r1 the script) are counted. Zone 33's board (look 93, script 16) stands at (35, 722), zone
415's sign of kind 1 (script 4) at (7, 3). About 30 s.
usage: run.sh field_boards.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from field_side_walls import warp  # noqa: E402
from nds import Nds  # noqa: E402

UP, DOWN, LEFT, RIGHT = range(4)
START_SCRIPT, TOWN, BOARD, HOUSE, SIGN = 0x0203E880, 33, 16, 415, 4
TAP, HOLD = [(("up",), 2), ((), 80)], [(("up",), 80)]
CLOSE = [(("up",), 4), ((), 100)]
# Zone, tile, facing, keys and frames, the script, how often it starts.
CASES = {
	"a step up to it": (TOWN, 35, 724, UP, [(("up",), 4), ((), 80)], BOARD, 1),
	"steps up to it, up held": (TOWN, 35, 725, UP, HOLD, BOARD, 1),
	"steps up to it with B": (TOWN, 35, 725, UP, [(("up", "b"), 80)], BOARD, 1),
	"a step to its tile, right": (TOWN, 34, 723, RIGHT, [(("right",), 4), ((), 60)], BOARD, 0),
	"below it facing left, up tapped": (TOWN, 35, 723, LEFT, TAP, BOARD, 1),
	"below it facing up, nothing held": (TOWN, 35, 723, UP, [((), 60)], BOARD, 0),
	"below it facing up, up tapped": (TOWN, 35, 723, UP, TAP, BOARD, 1),
	"closed by A, nothing held": (TOWN, 35, 724, UP, [*CLOSE, (("a",), 4), ((), 100)], BOARD, 1),
	"closed by A, up held": (TOWN, 35, 724, UP, [(("up",), 120), (("up", "a"), 4), (("up",), 40)], BOARD, 2),
	"a step up to the sign": (HOUSE, 7, 5, UP, [(("up",), 4), ((), 80)], SIGN, 1),
	"below the sign, up tapped": (HOUSE, 7, 4, UP, TAP, SIGN, 1),
}


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	bad = 0
	for name, (zone, x, z, facing, plan, script, wanted) in CASES.items():
		warp(nds, zone, x, z, facing)
		frame, starts = 0, []
		nds.hook("exec", START_SCRIPT, lambda a, n: starts.append((frame, nds.register("r1"))))
		for keys, frames in plan:
			nds.hold(*keys)
			for _ in range(frames):
				nds.run(1)
				frame += 1
		nds.hold()
		nds.hook("exec", START_SCRIPT, None)
		ok = [s for _, s in starts] == [script] * wanted
		bad += not ok
		print(f"{'ok ' if ok else 'BAD'} {name}: (frame, script) {starts}", flush=True)
	print("all as expected" if bad == 0 else f"{bad} not as expected")
	return bad != 0


if __name__ == "__main__":
	sys.exit(main())
