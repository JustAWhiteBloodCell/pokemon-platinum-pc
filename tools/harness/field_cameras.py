"""The field's camera by zone (overworld-view.md, The field camera): the 17 settings of overlay 5 + 0x27D64, picked by
the zone header's byte 0x15, against the camera block the game sets up (zone_camera.py), from the house state of
script_commands.py. The test-bed script after 73 is rewritten to `190 ZONE 0 X Z 1`, a zone of each setting in turn, at
its first warp point that has one.
Checked for each against the setting: distance, angle, half field of view, flat mark, near and far planes, the eye's
offset from the target, and whether the projection matrix has perspective. Then the player's height is raised in the
zone of setting 4: the frame the block's target follows on.
Pictures of the top screen go to .harness/work/cameras/ to look at.
usage: run.sh field_cameras.py ROM [SETTING...]
"""
import math
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "re"))
import script_commands as sc  # noqa: E402
import zone_camera as zc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from ndsfs import Narc, Rom  # noqa: E402
from script_commands import words  # noqa: E402

OVERLAY, TABLE, ROW, ROWS = 5, 0x27D64, 24, 17
ZONES, ZONE, ZONE_COUNT, SETTING, EVENTS = 0xE601C, 24, 593, 0x15, 0x10
WARP, END, DOWN, SCRIPT_AT = 190, 2, 1, 8
HELD, READY, RAISE, LAG_MOST = 4, 300, 0x10000, 20
PERSON_Y = 0x74
PROJECTION, FROM_DEPTH, CORNER = 0x021C5A94, 11, 15  # the matrix's copy in RAM; its w from depth, and its last value
EYE_NEAR = 16  # 4096ths of a unit
OUT = ROOT / ".harness/work/cameras"


def settings(rom: Rom) -> list[dict]:
	overlay = next(o for o in rom.overlays if o.id == OVERLAY)
	code = rom.file(overlay.file_id)
	out = []
	for k in range(ROWS):
		distance, x, y, z, _, flat, _, half, near, far = struct.unpack_from("<i4H2BH2i", code, TABLE + ROW * k)
		out.append({"distance": distance, "angles": (x, y, z), "flat": flat, "perspective": half, "near": near, "far": far})
	return out


def places(rom: Rom) -> dict[int, tuple[int, int, int]]:
	"""By setting, the first zone with a warp point and that point's tile."""
	arm9 = rom.data[rom.header.arm9[0]:]
	names = {p: i for i, p in rom.names.items()}
	events = Narc(rom.file(names["fielddata/eventdata/zone_event.narc"]))
	out = {}
	for zone in range(ZONE_COUNT):
		at = ZONES + ZONE * zone
		data = events.member(struct.unpack_from("<H", arm9, at + EVENTS)[0])
		skip = 0
		for size in (20, 32):  # signs and people come before the warps
			skip += 4 + size * struct.unpack_from("<I", data, skip)[0]
		if struct.unpack_from("<I", data, skip)[0]:
			out.setdefault(arm9[at + SETTING], (zone, *struct.unpack_from("<2H", data, skip + 4)))
	return out


def enter(nds: Nds, zone: int, x: int, z: int) -> None:
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	at = sc.handler(nds, 73)
	nds.hook("exec", at, lambda a, n: nds.write(nds.u32(nds.register("r0") + SCRIPT_AT) + 2,
	                                            words(WARP, zone, 0, x, z, DOWN) + words(END)))
	nds.hold("a")
	nds.run(HELD)
	nds.hold()
	nds.run(READY - HELD, render=2)
	nds.hook("exec", at, None)


def main() -> int:
	rom = Rom(Path(sys.argv[1]).read_bytes())
	rows, where = settings(rom), places(rom)
	nds = Nds(sys.argv[1], jit=False)
	OUT.mkdir(parents=True, exist_ok=True)
	bad = 0
	for k in [int(a) for a in sys.argv[2:]] or sorted(where):
		enter(nds, *where[k])
		nds.screenshot(OUT / f"{k}.png")
		blocks = zc.find_camera(bytes(nds.region("main")))
		if not blocks:
			print(f"setting {k}, zone {where[k]}: no camera block", flush=True)
			bad += 1
			continue
		got = zc.read_camera(nds, blocks[0])
		same = {f: got[f] == rows[k][f] for f in ("distance", "angles", "perspective", "flat", "near", "far")}
		eye = zc.close(zc.predicted_eye(got), got["eye"], EYE_NEAR)
		half = rows[k]["perspective"] * 2 * math.pi / 0x10000
		sine = abs(got["sin"] - zc.ONE * math.sin(half)) < 16
		w = [struct.unpack("<i", nds.read(PROJECTION + 4 * at, 4))[0] for at in (FROM_DEPTH, CORNER)]
		matrix = w == ([0, zc.ONE] if rows[k]["flat"] else [-zc.ONE, 0])
		ok = all(same.values()) and eye and sine and matrix
		bad += not ok
		print(f"setting {k}, zone {where[k]}: {'ok' if ok else (same, eye, sine, matrix, got)}; flat {rows[k]['flat']}; "
		      f"blocks {len(blocks)}", flush=True)
		if k == 4:
			base, y = got["address"], nds.u32(sc.PLAYER_RECORD + PERSON_Y)
			before = got["target"][1]
			nds.w32(sc.PLAYER_RECORD + PERSON_Y, y + RAISE)
			lag = next((f for f in range(1, LAG_MOST) if (nds.run(1), nds.u32(base + 36))[1] != before), None)
			print(f"  height raised by {RAISE:#x}: the target's y {before:#x} -> {nds.u32(base + 36):#x} after {lag} frames")
	print("all as the table says" if not bad else f"{bad} differ")
	return bad


if __name__ == "__main__":
	sys.exit(main())
