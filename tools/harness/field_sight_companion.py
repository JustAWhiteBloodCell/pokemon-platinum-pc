#!/usr/bin/env python3
"""Trainer sight beside the companion (trainer-sight.md; battle-doubles.md, Command 229 under the companion). Eterna
Forest (zone 203) has its trainers in facing pairs: 201 at (37, 67) looking right and 204 at (40, 67) looking left,
range 2 each, so a player at (38, 67) is in both sights. From the house state of script_commands.py, the test-bed
script after 73 is rewritten to warp to that tile and end, with the companion's flag (0x961) set and its trainer
variable (0x403F) at Cheryl (608). The field then runs with A pressed every 30 frames until the trainer loader
(0x02079170) starts the battle, or 3000 frames.

Predicted:
- both unbeaten: both are seen; 229 gives a multi battle beside Cheryl, block type 0x4B, trainers 201, Cheryl
  and 204;
- 204 beaten (flag 0x550 + 204): 201 alone is seen; the battle is a single one, block type 1, with Cheryl in the
  block as the partner and no second foe (as 229 with one enemy, battle-doubles.md).
Prints one line a case: the sightings, the block's type and trainers; exits 1 if any differs. About 2 min.
usage: run.sh tools/harness/field_sight_companion.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from battle_doubles import CHERYL, COMPANION_FLAG, COMPANION_VAR  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import TRAINER_LOADER, words  # noqa: E402

FOREST, TILE_X, TILE_Z, FACING_LEFT = 203, 38, 67, 2
WARP, END = 190, 2
REGISTER = 0x0203E8B0  # fills the approach records (field_sight.py)
FIRST_BEATEN, PAIR = 0x550, (201, 204)
FRAMES, PRESS_EVERY = 3000, 30
MULTI_TYPE, SINGLE_TYPE = 0x4B, 1


def run(nds: Nds, beaten: tuple[int, ...]) -> tuple[int, tuple | None]:
	"""The sightings, and the loader's block (type and the three trainer words) if a battle began."""
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	for t in beaten:
		sc.set_flag(FIRST_BEATEN + t)(nds)
	sc.set_flag(COMPANION_FLAG)(nds)
	nds.w16(sc.variable(COMPANION_VAR), CHERYL)
	done, seen, block = [False], [0], []

	def on73(addr, size):
		if not done[0]:
			done[0] = True
			at = nds.u32(nds.register("r0") + 8) + 2  # the context's script position: 73's operand
			nds.write(at, words(WARP, FOREST, 0, TILE_X, TILE_Z, FACING_LEFT) + words(END))

	def onload(addr, size):
		p = nds.register("r0")
		block.append((nds.u32(p), nds.u32(p + 0x1C), nds.u32(p + 0x20), nds.u32(p + 0x24)))

	nds.hook("exec", sc.handler(nds, 73), on73)
	nds.hook("exec", REGISTER, lambda a, s: seen.__setitem__(0, seen[0] + 1))
	nds.hook("exec", TRAINER_LOADER, onload)
	for frame in range(FRAMES):
		nds.hold(*(("a",) if frame % PRESS_EVERY < 4 else ()))
		nds.run(1)
		if block:
			break
	nds.hold()
	for a, kind in ((sc.handler(nds, 73), "exec"), (REGISTER, "exec"), (TRAINER_LOADER, "exec")):
		nds.hook(kind, a, None)
	return seen[0], (block[0] if block else None)


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	failed = 0
	# (name, beaten, sightings, the block: type, foe 1, partner, foe 2)
	cases = [("pair, both unbeaten", (), 2, (MULTI_TYPE, PAIR[0], CHERYL, PAIR[1])),
	         ("204 beaten: 201 alone", (PAIR[1],), 1, (SINGLE_TYPE, PAIR[0], CHERYL, 0))]
	for name, beaten, want_seen, want in cases:
		seen, block = run(nds, beaten)
		ok = seen == want_seen and block == want
		failed += not ok
		shown = f"type {block[0]:#x}, trainers {block[1:]}" if block else "no battle"
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {seen} sighting call(s); {shown}", flush=True)
	nds.close()
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
