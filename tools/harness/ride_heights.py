"""Where the player is drawn while 191 climbs and 193 carries (script-commands/100-199.md, Commands 191 and 193).

The game's own facing scripts run as in field_climb.py, and the player's position (+0x70, 16.16) and hop (+0x80, 20.12)
are read after each frame. Checked, frames counted from the command:
- the climb, walls of 8 up in zone 469, of 2 left in zone 336 and of 2 down in zone 132: 16 frames of a hop onto the
  wall's first tile, a tile in 8 frames on the wall after 2 frames of rest, and 16 frames of a hop off it, both hops as
  high as a hop onto water; a step may come a frame early (one does, in zone 132). The height is the plates' at the
  player's very place, on the wall a tile up or down for each tile along;
- the climb's ride, by what the 3D library is given for it: turned about the vertical axis only, so that the model, which
  faces down at rest, faces the player's way; on the wall's first tile in the hop, then at the player's very place;
- the waterfall of zone 172, 14 tiles high and 2 long, each in 64 steps of 2 frames: up, the height changes from frame
  126 to 252 and the place from 190 to 316; down, the place from 126 and the height from 190.
About 2 min. usage: run.sh ride_heights.py ROM"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_climb as fc  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

PLACE, HOP, ONE, UNIT, FINE = 0x70, 0x80, 0x10000, 0x1000, 0.01
HOP_HEIGHTS, HOP_STEPS = (8, 11, 12, 11, 9, 6, 0, 0, 0), 8  # the last again, for a hop a frame ahead
FIRST, STEPS, SECOND = 126, 64, 190  # the waterfall's halves, in frames from 193 and steps of 2 frames
END = 316
LIBRARY = 0x021C5B6C  # the place (20.12, pixels) the 3D library draws a model at; its turn is 36 bytes before, its scale after
TURNS = {(-1, 2): (-1, 0, 0, 0, 1, 0, 0, 0, -1), (1, 2): (1, 0, 0, 0, 1, 0, 0, 0, 1), (-1, 0): (0, 0, 1, 0, 1, 0, -1, 0, 0)}


class Watched:
	"""The harness with the player's (x, y, z, hop) kept for each frame from 191 or 193 on."""
	def __init__(self, nds: Nds):
		self.nds, self.mounts, self.rows, self.models = nds, {sc.handler(nds, 191), sc.handler(nds, 193)}, None, []
		nds.hook("write", LIBRARY + 20, self.model)

	def model(self, _address: int, _size: int) -> None:
		if self.rows:
			v = struct.unpack("<12i", self.nds.read(LIBRARY - 36, 48))
			self.models.append((len(self.rows) - 1, tuple(x / UNIT for x in v[:9]), tuple(x / UNIT / 16 for x in v[9:])))

	def __getattr__(self, name):
		return getattr(self.nds, name)

	def hook(self, kind, addr, f):
		def started(a, n):
			self.rows, self.models = [], []
			f(a, n)
		return self.nds.hook(kind, addr, started if addr in self.mounts and f else f)

	def run(self, frames, **options):
		self.nds.run(frames, **options)
		if self.rows is not None:
			got = struct.unpack("<5i", self.nds.read(sc.PLAYER_RECORD + PLACE, 20))
			self.rows.append(tuple(v / ONE for v in got[:3]) + (got[4] / UNIT,))


def climb_ok(rows: list, axis: int, way: int) -> tuple[bool, int, int]:
	"""The frame each hop starts, and whether the way between goes by the rule."""
	hops = [f for f in range(1, len(rows)) if rows[f][3] == HOP_HEIGHTS[0] and rows[f - 1][3] == 0]
	if len(hops) != 2:
		return False, -1, -1
	on, off = hops
	ok = True
	for start in hops:
		for f in range(HOP_STEPS * 2):
			went = rows[start + f][axis] - rows[start - 1][axis]
			steps = (f // 2, (f + 1) // 2)
			ok &= any(rows[start + f][3] == HOP_HEIGHTS[k] for k in steps)
			ok &= any(abs(went - way * min(k + 1, HOP_STEPS) / HOP_STEPS) < FINE for k in steps)
	middle = [rows[f][axis] for f in range(on + HOP_STEPS * 2 - 1, off)]
	ok &= middle[0] == middle[1] and all(abs(abs(b - a) - 0.25) < FINE for a, b in zip(middle[2:-2:2], middle[4::2]))
	return ok, on, off


def ride_ok(nds: Watched, axis: int, way: int, on: int, off: int) -> bool:
	"""Every second frame from the hop to the wall's end draws a model with the ride's turn at the ride's place."""
	first = nds.rows[on + HOP_STEPS * 2 - 1]
	missed = 0
	for f in range(on, off - 2):
		places = [first] if f < on + HOP_STEPS * 2 - 1 else nds.rows[f - 1:f + 2]
		drawn = [at for g, turn, at in nds.models if g in (f, f + 1) and turn == TURNS[way, axis]]
		missed += not any(max(abs(a - b) for a, b in zip(at, p)) < FINE for at in drawn for p in places)
	return missed == 0


def fall_ok(rows: list, up: bool) -> bool:
	(_, y0, z0, _), (_, y1, z1, _) = rows[FIRST - 2], rows[END]
	for f in range(FIRST - 2, END + 1):
		first = min(max((f - FIRST) // 2 + 1, 0), STEPS) / STEPS
		second = min(max((f - SECOND) // 2 + 1, 0), STEPS) / STEPS
		high, along = (first, second) if up else (second, first)
		if abs(rows[f][1] - y0 - (y1 - y0) * high) > FINE or abs(rows[f][2] - z0 - (z1 - z0) * along) > FINE:
			return False
	return True


def main() -> int:
	nds, failed = Watched(Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")), 0
	for name, warp, axis, way, rise in (("wall of 8 up", (469, 0, 705, 340, 0), 2, -1, 8), ("wall of 2 left", (336, 0, 692, 781, 2), 0, -1, 2),
	                                    ("wall of 2 down", (132, 0, 691, 614, 1), 2, 1, -2)):
		fc.ran(nds, warp, None)
		ok, on, off = climb_ok(nds.rows, axis, way)
		slope = [(rows_a[1] - rows_b[1]) / (rows_a[axis] - rows_b[axis]) for rows_a, rows_b in
		         zip(nds.rows[on + 20:off - 2], nds.rows[on + 18:off - 4]) if rows_a[axis] != rows_b[axis]]
		ok &= bool(slope) and all(abs(abs(s) - 1) < FINE for s in slope) and abs(nds.rows[-1][1] - nds.rows[0][1] - rise) < FINE
		turned = ok and ride_ok(nds, axis, way, on, off)
		print(f"\n{'ok  ' if turned else 'FAIL'} {name}: the ride's place and turn", flush=True)
		failed += not ok or not turned
		print(f"\n{'ok  ' if ok else 'FAIL'} {name}: hops at {on} and {off}, {nds.rows[0][1]:.3f} to {nds.rows[-1][1]:.3f}", flush=True)
	for name, warp, held, up in (("waterfall up", (172, 0, 843, 574, 0), "up", True),
	                             ("waterfall down", (172, 0, 843, 563, 1), "down", False)):
		fc.ran(nds, warp, held)
		ok = fall_ok(nds.rows, up)
		failed += not ok
		print(f"\n{'ok  ' if ok else 'FAIL'} {name}: {nds.rows[0][1]:.3f} to {nds.rows[END][1]:.3f}", flush=True)
	nds.close()
	return failed


if __name__ == "__main__":
	sys.exit(main())
