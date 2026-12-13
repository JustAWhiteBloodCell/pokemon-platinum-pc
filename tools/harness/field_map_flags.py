"""Flags 0-63 and variables 0x4000-0x401F on a map load (map-load.md), from the house state of
script_commands.py: as the test-bed script's 73 starts, its script after 73 becomes 190 to the case's place, then 2.
Flags 30, 63 and 64 are set and variables 0x4000, 0x401F and 0x4020 written (as 73 starts for the warp, 200 frames
on for the rest), the case's key is held for its frames, and they are read 60 frames later, with the zone
(0x0227F430) and the frames on which the clearing routine (0x0203F1C4, the explainer's) starts. Each from a fresh load:
- warp: 190 to Twinleaf (411) at (105, 876);
- edge: 190 to Route 202 (343) at (175, 802), then up held 40 frames, across z 800 into Jubilife (3);
- stay: 190 to Route 202 at (175, 812), nothing held.
warp and edge clear flags 30 and 63 and variables 0x4000 and 0x401F and keep flag 64 (and on the warp 0x4020; on
entering Jubilife it reads 97, written by that zone's load); stay keeps all six.
About 40 s. usage: run.sh field_map_flags.py ROM
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import Nds  # noqa: E402
from script_commands import words  # noqa: E402

FLAGS, VARIABLES, MARK = (30, 63, 64), (0x4000, 0x401F, 0x4020), 0x1234
CLEARED_FLAGS, CLEARED_VARIABLES = {30, 63}, {0x4000, 0x401F}
TWINLEAF, ROUTE_202, JUBILIFE, UP = 411, 343, 3, 0
READY, AFTER = 200, 60
ZONE = 0x0227F430  # the current zone (field_level_scripts.py)
CLEAR = 0x0203F1C4  # the routine that clears them, by the explainer's reading
# name: (zone and tile 190 warps to, marked before the warp, key held, frames held, zone after)
CASES = {
	"warp": ((TWINLEAF, 105, 876), True, None, 0, TWINLEAF),
	"edge": ((ROUTE_202, 175, 802), False, "up", 40, JUBILIFE),
	"stay": ((ROUTE_202, 175, 812), False, None, 0, ROUTE_202),
}


def mark(nds: Nds) -> None:
	for f in FLAGS:
		sc.set_flag(f)(nds)
	for v in VARIABLES:
		nds.w16(sc.variable(v), MARK)


def read(nds: Nds) -> tuple[dict, dict]:
	flags = {f: bool(nds.u8(sc.flag(f)[0]) & sc.flag(f)[1]) for f in FLAGS}
	return flags, {v: nds.u16(sc.variable(v)) for v in VARIABLES}


def place(nds: Nds, zone: int, x: int, z: int, marked: bool) -> None:
	"""Command 190 to the place, run from the test-bed script; marked first if `marked`."""
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)

	def on73(addr, size):
		if marked:
			mark(nds)
		nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, zone, 0, x, z, UP) + words(2))

	start = sc.handler(nds, 73)
	nds.hook("exec", start, on73)
	nds.hold("a")
	for f in range(READY):
		if f == 4:
			nds.hold()
		nds.run(1)
	nds.hook("exec", start, None)


def run(nds: Nds, case: tuple) -> tuple[dict, dict, int, list[int]]:
	at, marked, key, frames, _ = case
	place(nds, *at, marked)
	if not marked:
		mark(nds)
	clears, frame = [], [0]
	nds.hook("exec", CLEAR, lambda a, n: clears.append(frame[0]))
	if key:
		nds.hold(key)
	for frame[0] in range(frames + AFTER):
		if frame[0] == frames:
			nds.hold()
		nds.run(1)
	nds.hook("exec", CLEAR, None)
	flags, variables = read(nds)
	return flags, variables, nds.u16(ZONE), clears


def main() -> int:
	nds = Nds(sys.argv[1], jit=False)
	got = {name: run(nds, case) for name, case in CASES.items()}
	nds.close()
	cleared = ({f: f not in CLEARED_FLAGS for f in FLAGS}, {v: 0 if v in CLEARED_VARIABLES else MARK for v in VARIABLES})
	kept = ({f: True for f in FLAGS}, {v: MARK for v in VARIABLES})
	failed = 0
	for name, case in CASES.items():
		flags, variables, zone, clears = got[name]
		print(f"{name}: zone {zone}, flags {flags}, variables {variables}, cleared at {clears}", flush=True)
		want = kept if name == "stay" else cleared
		if name == "edge":  # something in Jubilife's load writes 0x4020 (97), so it says nothing here
			variables.pop(0x4020)
			want = (want[0], {v: n for v, n in want[1].items() if v != 0x4020})
		ok = zone == case[4] and (flags, variables) == want
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} {name}: {'keeps all six' if name == 'stay' else 'clears 0-63 only'}", flush=True)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
