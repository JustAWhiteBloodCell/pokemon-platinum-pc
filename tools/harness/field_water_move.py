"""The Pastoria Gym's water as it moves (field-movement.md, The Pastoria Gym), from the house state of
script_commands.py: warped (190) into the gym, zone 122, onto a switch's tile, the water at level 1, then 368 once.
Logged by frame from the 368: the height of the water's model, the one placed at the block's middle, (16, 2, 16) in tiles.
Checked: on the switches of 0xF1 (9, 14) and 0xEF (3, 6) the height first changes 30 frames after the 368, moves a
16th of a tile every 2 frames, and stands at 0 or 4 tiles after 92; on 0xF0 (17, 9) it stays. With OUT, a picture of
the top screen at levels 1 and 0 or 2.
About 30 s. usage: run.sh field_water_move.py ROM [OUT]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

GYM, SWITCH = 122, 368
TILE, ONE = 0x10000, 0x1000
MIDDLE = (16 * TILE, 2 * TILE, 16 * TILE)
# A placed model: its place, its turn, its size.
PLACED = struct.pack("<9i", *MIDDLE, 0, 0, 0, ONE, ONE, ONE)
FRAMES, AFTER = 800, 110


def heights(nds: Nds, x: int, z: int, out: Path | None) -> list[int]:
	"""The water's height by frame from the 368."""
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	pressed = []

	def on73(addr, size):
		nds.write(nds.u32(nds.register("r0") + 8) + 2, words(190, GYM, 0, x, z, 0, SWITCH, 76, 25, 0, 2))

	hooks = {sc.handler(nds, 73): on73, sc.handler(nds, SWITCH): lambda a, n: pressed.append(True)}
	for a, f in hooks.items():
		nds.hook("exec", a, f)
	nds.hold("a")
	got, at = [], None
	for f in range(FRAMES):
		if f == 4:
			nds.hold()
		after = len(got)
		nds.run(1, render=1 if out and pressed and after in (3, 4, 104, 105) else 0)
		if not pressed:
			continue
		if at is None:
			ram = bytes(nds.region("main"))
			places = [k for k in range(0, len(ram) - len(PLACED), 4) if ram.startswith(PLACED, k)]
			if len(places) != 1:
				raise SystemExit(f"{len(places)} models at the gym's middle")
			at = 0x02000000 + places[0] + 4
		got.append(struct.unpack("<i", nds.read(at, 4))[0])
		if out and after in (4, 105):
			nds.screenshot(str(out / f"water-{x}-{z}-{after}.png"))
		if after == AFTER:
			break
	for a in hooks:
		nds.hook("exec", a, None)
	return got


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	out = Path(sys.argv[2]) if len(sys.argv) > 2 else None
	failed = 0
	for (x, z), way in (((9, 14), -1), ((3, 6), 1), ((17, 9), 0)):
		got = heights(nds, x, z, out)
		steps = [0 if t < 30 else min((t - 30) // 2 + 1, 32) for t in range(AFTER + 1)]
		ok = got == [MIDDLE[1] + way * s * ONE for s in steps]
		failed += not ok
		changes = [t for t in range(1, len(got)) if got[t] != got[t - 1]]
		print(f"\n{'ok  ' if ok else 'FAIL'} switch ({x}, {z}): {got[0] / TILE} to {got[-1] / TILE} tiles, "
		      f"moves at {changes[:3]}..{changes[-2:]}", flush=True)
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
