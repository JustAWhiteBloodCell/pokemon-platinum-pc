"""The honey trees in the field (docs/re/script-commands/200-299.md, Commands 295-298): warps the player before a tree with
two honeys in the bag, writes the tree's record, faces up and presses A. Checked, for the trees of zones 354 and 256:
- A starts the tree's script (command 296 runs) from the prop's tile and the one left of it, and from no tile beside them;
- bare, YES takes one honey and runs 295 once; the record's minutes become 1440, or 0 with the group 0;
- slathered less than six hours ago (1081 minutes left), nothing is asked and the record is kept;
- at 1080 minutes the battle starts (297), the minutes are 0 as it runs, and game record 7 goes up by one.
usage: run.sh honey_talk.py ROM
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_snow_ice as fs  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

HONEY, UP = 0x5E, 0
TREES = 0x0227E1B0 + 0x7F34  # block 0's honey trees: the last tree, then 8 bytes a tree
CASES = ((354, 4, 433, 731), (256, 20, 37, 45))  # zone, tree, the prop's tile
ADD_RECORD, HONEY_RECORD = 0x0202CF28, 7
GIVE, TAKE, WARP = 123, 124, 190


def before_tree(nds: Nds, zone: int, x: int, z: int) -> None:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	at = sc.handler(nds, 73)
	nds.hook("exec", at, lambda a, n: nds.write(nds.u32(nds.register("r0") + 8) + 2,
	                                             words(GIVE, HONEY, 2, 0x8004, WARP, zone, 0, x, z, UP, 2)))
	nds.hold("a")
	nds.run(4)
	nds.hold()
	nds.run(fs.READY)
	nds.hook("exec", at, None)


def pressed(nds: Nds, tree: int, record: tuple, frames: int, presses: bool) -> tuple[list, tuple]:
	"""The commands seen after A, and the tree's record at the end."""
	nds.write(TREES + 4 + 8 * tree, struct.pack("<i4B", *record))
	log = []
	hooks = {sc.handler(nds, c): (lambda a, n, c=c: log.append(c)) for c in (TAKE, 295, 296, 297)}
	hooks[ADD_RECORD] = lambda a, n: log.append("record") if nds.register("r1") == HONEY_RECORD else None
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	for f in range(0, frames, 30):
		if f == 0 or presses:
			nds.hold("a")
			nds.run(4)
			nds.hold()
			nds.run(26)
		else:
			nds.run(30)
	for a in hooks:
		nds.hook("exec", a, None)
	return log, struct.unpack("<i4B", nds.read(TREES + 4 + 8 * tree, 8))


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	failed = 0

	def check(what: str, ok: bool, got) -> None:
		nonlocal failed
		failed += not ok
		print(f"\n== {'ok' if ok else 'FAILED'}: {what}: {got}", flush=True)

	for zone, tree, x, z in CASES:
		for dx in (-2, -1, 0, 1):
			before_tree(nds, zone, x + dx, z + 1)
			log, _ = pressed(nds, tree, (1081, 0, 0, 1, 1), 60, False)
			check(f"zone {zone}, {dx:+} from the prop", (296 in log) == (dx in (-1, 0)), log)
		before_tree(nds, zone, x, z + 1)
		log, record = pressed(nds, tree, (0, 0, 0, 0, 0), 900, True)
		check(f"zone {zone}, bare", log[:3] == [296, TAKE, 295] and record[0] == (1440 if record[3] else 0), (log, record))
		before_tree(nds, zone, x, z + 1)
		log, record = pressed(nds, tree, (1081, 2, 1, 2, 1), 600, False)
		check(f"zone {zone}, waiting", log == [296] and record == (1081, 2, 1, 2, 1), (log, record))
		before_tree(nds, zone, x, z + 1)
		log, record = pressed(nds, tree, (1080, 2, 1, 2, 1), 300, False)
		check(f"zone {zone}, ready", log == [296, 297, "record"] and record == (0, 2, 1, 2, 1), (log, record))
	nds.close()
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
