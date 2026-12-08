#!/usr/bin/env python3
"""When a zone's level scripts run, by type (field-movement.md, Level scripts). The runner 0x0203F5C0 (r1 = the type,
the explainer's reading) and the number-to-file routine 0x0203EB20 (r2 = the script number) are hooked; a zone's level
script file is changed by writing its header's +6 in RAM before the zone is entered (game-scripts.md, Level scripts).
Cases, each from a fresh load, interpreter:
- edge: from grass-jit.dst (Route 201, zone 342) left, then down into Twinleaf (411) across the border, with 411's
  own file, file 897 (no entries) and file 985 (type 2, and rows on 0x40A4 and 0x410F) with those variables set;
- bag: with 411 given file 907 (types 4 and 2), 917 (types 3 and 2) or 1045 (types 2, 4 and 3), the border crossed,
  then the bag opened and closed; and 1045 with its type 4 number changed in RAM to a script that ends at once;
- warp: from whiteout-center.dst (zone 420), B through the nurse's talk, then down out of the door into 418 given
  file 907 or 917.
Prints, by case, the frame the zone changed, the frames the player reached each tile, the runner's calls of types 2-4
and the scripts started, by frame. About 2 min. usage: run.sh field_level_scripts.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

RUNNER = 0x0203F5C0  # runs the zone's level script of type r1
NUMBER = 0x0203EB20  # turns script number r2 into a file
ZONE = 0x0227F430  # the zone; its +12 the player's z tile (bag_use.py)
ZONE_TABLE, ZONE_SIZE, LEVEL_WORD = 0x020E601C, 24, 6
GRASS = ROOT / ".harness/states/grass-jit.dst"
CENTRE = ROOT / ".harness/states/whiteout-center.dst"
ROWS = 1
MAIN = 0x02000000
# File 1045 as loaded: type 2 script 1, type 4 script 2, type 3 script 3. Type 4's number (byte 6) becomes Twinleaf's
# script 1, which ends at once, after the border is crossed and before the bag opens.
FILE_1045 = bytes([2, 1, 0, 0, 0, 4, 2, 0, 0, 0, 3, 3, 0, 0, 0, 0])
TYPE4_NUMBER, ENDING_SCRIPT, PATCH_FRAME = 6, 1, 230
EDGE_KEYS = [("left", 1, 40), ("down", 40, 215)]
BAG_KEYS = EDGE_KEYS + [("x", 240, 242), ("down", 255, 257), ("a", 265, 267), ("b", 385, 387), ("b", 415, 417)]
TALK_FRAMES, WALK_END = 1800, 2200
WARP_KEYS = [("b", f, f + 2) for f in range(1, TALK_FRAMES, 20)] + [("down", TALK_FRAMES, WALK_END)]


def case(nds: Nds, state: Path, frames: int, keys: list, zone: int, level_file: int | None,
		 variables: dict[int, int], patch: tuple[bytes, int, int] | None = None) -> dict:
	nds.load(str(state))
	if level_file is not None:
		nds.w16(ZONE_TABLE + ZONE_SIZE * zone + LEVEL_WORD, level_file)
	for v, value in variables.items():
		nds.w16(sc.variable(v), value)
	frame, calls, started = [0], [], []
	nds.hook("exec", RUNNER, lambda a, n: calls.append((frame[0], nds.register("r1"))))
	nds.hook("exec", NUMBER, lambda a, n: started.append((frame[0], nds.register("r2"))))
	where, tiles, entered = nds.u16(ZONE), [], None
	z = nds.u16(ZONE + 12)
	for f in range(1, frames + 1):
		frame[0] = f
		if patch and f == patch[2]:
			# The loaded level script file, found by its bytes: one byte rewritten.
			ram = bytes(nds.region("main"))
			at = ram.find(patch[0])
			if at >= 0:
				nds.write(MAIN + at + patch[1], bytes([ENDING_SCRIPT]))
		nds.hold(*[k for k, start, end in keys if start <= f < end])
		nds.run(1)
		if nds.u16(ZONE) != where:
			where, entered = nds.u16(ZONE), f
		if nds.u16(ZONE + 12) != z:
			z = nds.u16(ZONE + 12)
			tiles.append(f)
	nds.hold()
	nds.hook("exec", RUNNER, None)
	nds.hook("exec", NUMBER, None)
	return {"entered": entered, "tiles": tiles[-6:], "types": [c for c in calls if c[1] != ROWS], "started": started}


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	twinleaf, outside = 411, 418
	edge = [("own", None, {}), ("empty", 897, {}), ("rows none", 985, {0x40A4: 7, 0x410F: 0}),
			("rows first", 985, {0x40A4: 0, 0x410F: 1}), ("rows second", 985, {0x40A4: 7, 0x410F: 1}),
			("rows third", 985, {0x40A4: 3, 0x410F: 1})]
	for name, level, variables in edge:
		print("edge", name, case(nds, GRASS, 300, EDGE_KEYS, twinleaf, level, variables), flush=True)
	for level in (907, 917, 1045):
		print("bag", level, case(nds, GRASS, 640, BAG_KEYS, twinleaf, level, {}), flush=True)
	print("bag 1045 ending", case(nds, GRASS, 640, BAG_KEYS, twinleaf, 1045, {}, (FILE_1045, TYPE4_NUMBER, PATCH_FRAME)),
		  flush=True)
	for level in (907, 917):
		print("warp", level, case(nds, CENTRE, 2100, WARP_KEYS, outside, level, {}), flush=True)
	return 0


if __name__ == "__main__":
	sys.exit(main())
