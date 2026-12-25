"""The field's camera over a zone's edge (overworld-view.md, The field camera): which setting it keeps.

Routes 206 and 207 (zones 350 and 353) get camera settings in their headers; the player walks over the edge between them
and back, and is warped into each. Printed: the camera block's distance and angle before, on every change, and 120
frames after. Checked: a walk over the edge changes neither, and a warp sets the zone's.
usage: run.sh zone_camera_edge.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_cameras as fc  # noqa: E402
import field_snow_ice as fs  # noqa: E402
import zone_camera as zc  # noqa: E402
from nds import Nds  # noqa: E402
from ndsfs import Rom  # noqa: E402

HEADERS, ZONE_WORD = 0x020E601C, 0x0227F496
NORTH, SOUTH, TILE, OVER = 350, 353, (302, 701), (302, 708)
USUAL, OTHER = 0, 11  # Route 201's setting and Sunyshore's
WALK, AFTER = 90, 120


def camera(nds: Nds) -> tuple:
	got = zc.read_camera(nds, zc.find_camera(bytes(nds.region("main")))[0])
	return got["distance"], tuple(got["angles"]), got["perspective"]


def main() -> int:
	rows, failed = fc.settings(Rom(Path(sys.argv[1]).read_bytes())), 0
	nds, load = Nds(sys.argv[1], jit=False), None
	load = nds.load
	table = {k: (rows[k]["distance"], tuple(rows[k]["angles"]), rows[k]["perspective"]) for k in (USUAL, OTHER)}
	print("settings", table)
	for north, south in ((USUAL, OTHER), (OTHER, USUAL)):
		def loaded(path):
			load(path)
			nds.write(HEADERS + fc.ZONE * NORTH + fc.SETTING, bytes([north]))
			nds.write(HEADERS + fc.ZONE * SOUTH + fc.SETTING, bytes([south]))

		def check(name, got, want):
			nonlocal failed
			failed += got != want
			print(f"{'ok  ' if got == want else 'FAIL'} {north}|{south} {name}: {got}", flush=True)

		nds.load = loaded
		fs.start(nds, NORTH, *TILE)
		check("warped into the north", camera(nds), table[north])
		for way in ("down", "up"):
			nds.hold(way)
			nds.run(WALK)
			nds.hold()
			nds.run(AFTER)
			check(f"walked {way} over the edge", camera(nds), table[north])
		fs.start(nds, SOUTH, *OVER)
		check("warped into the south", camera(nds), table[south])
	nds.close()
	return failed


if __name__ == "__main__":
	sys.exit(main())
