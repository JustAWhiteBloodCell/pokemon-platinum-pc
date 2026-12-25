"""What a push with Strength and a filled hole look like (docs/re/field-movement.md, Strength;
docs/re/boulder-holes.md). The push is field_strength.py's, down three times: the player's animation (the billboard at
record + 0x108 + 4: the sequence at +0xB6, the frame, 20.12, at +0xB8) and shift (+0x7C, x, y and z, 20.12 pixels) by
frame. The hole is field_fill.py's, value 8: the shift of the drawn boulder's height (+0x8C) by frame from T, the one
its tile changes on. Checked, with P the frame a boulder's tile changes in a push: the player's frame rises 1 every 2
frames from P - 30 to P - 16, 8 in all, and then stays to P + 3, and the player has no shift; the settling boulder is
up and down one pixel by turns, up first, 2 frames each, 7 times from T + 27, and back in its place at T + 41.
About 1 min. usage: run.sh boulder_looks.py ROM"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import field_fill as ff  # noqa: E402
import field_strength as fs  # noqa: E402
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402

BILLBOARD, SEQUENCE, FRAME, SHIFT, SETTLE = 0x10C, 0xB6, 0xB8, 0x7C, 0x8C
ONE = 0x1000  # a frame, or a pixel


class Watched:
	"""The harness, which also notes what `note` gives after each frame run."""

	def __init__(self, nds: Nds, note) -> None:
		self.nds, self.note, self.rows = nds, note, []

	def __getattr__(self, name: str):
		return getattr(self.nds, name)

	def run(self, frames: int, **more) -> None:
		self.nds.run(frames, **more)
		self.rows.append(self.note(self.nds))


def shift(nds: Nds, record: int) -> tuple[int, int, int]:
	return struct.unpack("<3i", nds.read(record + SHIFT, 12))


def player(nds: Nds) -> tuple:
	picture = nds.u32(sc.PLAYER_RECORD + BILLBOARD)
	if not 0x02000000 <= picture < 0x02400000:
		return None, None, shift(nds, sc.PLAYER_RECORD)
	return nds.u16(picture + SEQUENCE), nds.u16(picture + FRAME), shift(nds, sc.PLAYER_RECORD)


def boulder(nds: Nds) -> int | None:
	record = ff.record(nds, (ff.BOULDER, ff.FILLED))
	return struct.unpack("<i", nds.read(record + SETTLE, 4))[0] if record else None


def changes(rows: list) -> list:
	"""Each value with the frame it comes on, from 0."""
	return [(f, row) for f, row in enumerate(rows) if f == 0 or row != rows[f - 1]]


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	watched = Watched(nds, player)
	_, tiles, steps, _ = fs.pushed(watched, True)
	rows = watched.rows[-1450:]
	print("\nboulder's tiles", tiles, "the player's", steps, flush=True)
	# From the second push on, the frame before it is a step's end: the counter is back at a standing picture.
	failed = 0
	for at, _ in tiles[1:]:
		seen = [(f - 32, row) for f, row in changes(rows[at - 32:at + 4])]
		start = seen[0][1][1]
		wanted = [(-32, start)] + [(-30 + 2 * k, start + ONE * (k + 1)) for k in range(8)]
		got = [(f, row[1]) for f, row in seen]
		ok = [w for _, w in got] == [w for _, w in wanted] and all(row[2] == (0, 0, 0) for _, row in seen)
		failed += not ok
		print(f"{'ok  ' if ok else 'FAIL'} the push to {at}: frames {[(f, w // ONE) for f, w in got]}", flush=True)
	watched = Watched(nds, boulder)
	fill = ff.run(watched, fill=True)
	rows = watched.rows[-ff.FRAMES:]
	print("\nreached the hole", fill["reached"], flush=True)
	got = changes(rows[fill["reached"]:fill["reached"] + 100])
	ok = got == [(0, 0)] + [(27 + 2 * k, ONE if k % 2 == 0 else -ONE) for k in range(7)] + [(41, 0)]
	failed += not ok
	print(f"{'ok  ' if ok else 'FAIL'} the filled hole's boulder settles: {got}", flush=True)
	nds.close()
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
