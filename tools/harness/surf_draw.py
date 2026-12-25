#!/usr/bin/env python3
"""Checks how the game draws the surfing player (docs/re/field-moves.md, Surfing; docs/design/field-moves.md).

From the house state of script_commands.py, as the test-bed script's 73 starts, the test-bed script after 73 is
rewritten to `150 387 5 0 0x800D` (Surf's cut-in), `190 411 0 108 890 1` (Twinleaf, on the pond's bank, facing down),
`192 0` (surf onto the faced water), a cry and 2. The player's record (script_commands.PLAYER_RECORD) is read after
every frame from 192's. Claims checked, with H the first frame the hop's height (+0x80) is not 0:
- the hop: the place along z (+0x78, 20.12) grows by 2 units every second frame from H to H + 14, 16 units in all;
  the height (+0x80) is HOP units (20.12) for two frames each from H, then 0;
- the look (+0x10) becomes SEATED (the boy's seated look) after the hop, by H + 18; with `girl`, the profile's
  gender byte (script_commands.GENDER) is set to 1 as 73 starts, and the look becomes SEATED_GIRL;
- the rise (+0x8C), from the frame after the look changes, for 192 frames: RISE_LOW + a quarter unit every second frame up
  to RISE_HIGH and back down, a cycle of 48 frames, as play.cpp's surfRise draws it from some frame on.

About 30 s. usage: run.sh surf_draw.py ROM [girl]
"""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import script_commands as sc  # noqa: E402
from nds import ROOT, Nds  # noqa: E402
from script_commands import words  # noqa: E402

HOP = [8, 11, 12, 11, 9, 6]
SEATED, SEATED_GIRL = 178, 179
GENDER = 0x0227E230  # the profile's gender byte (game-scripts.md, command 333)
RISE_LOW, RISE_HIGH = 8, 11
SEEN = 192


def rise(frames: int) -> float:
	step = (frames // 2) % 24
	return RISE_LOW + step / 4 if step <= 12 else RISE_HIGH - (step - 12) / 4


def records(nds: Nds, girl: bool) -> list[tuple[int, ...]]:
	"""The player's record after each frame from 192's, as 64 words; the player the girl when `girl`."""
	nds.load(str(sc.HOUSE))
	sc.keys(nds, sc.TO_HER)
	patch = words(150, 387, 5, 0, 0x800D) + words(190, 411, 0, 108, 890, 1) + words(192, 0) + words(76, 25, 0, 2)
	at, frame = [], [0]
	def start(_a: int, _n: int) -> None:
		nds.write(nds.u32(nds.register("r0") + 8) + 2, patch)
		if girl:
			nds.write(GENDER, bytes([1]))

	nds.hook("exec", sc.handler(nds, 73), start)
	nds.hook("exec", sc.handler(nds, 192), lambda a, n: at.append(frame[0]))
	nds.hold("a")
	out = []
	for f in range(900):
		frame[0] = f
		if f == 4:
			nds.hold()
		nds.run(1)
		if at:
			out.append(struct.unpack("<64i", nds.read(sc.PLAYER_RECORD, 256)))
			if len(out) > 400:
				break
	return out


def main() -> int:
	nds = Nds(sys.argv[1], jit=False, battery=ROOT / ".harness/battery/field_timing")
	girl = sys.argv[2:] == ["girl"]
	seated = SEATED_GIRL if girl else SEATED
	recs = records(nds, girl)
	word = lambda k, off: recs[k][off // 4]  # noqa: E731
	ok = True

	def claim(good: bool, text: str) -> None:
		nonlocal ok
		ok &= good
		print(("ok   " if good else "FAIL ") + text)

	h = next((k for k in range(len(recs)) if word(k, 0x80) != 0), None)
	claim(h is not None, f"the hop starts (+0x80 not 0) at frame {h}")
	if h is None:
		return 1
	z = [word(k, 0x78) for k in range(h - 1, h + 16)]
	steps = [z[i + 1] - z[i] for i in range(len(z) - 1)]
	claim(steps == [8192, 0] * 8, f"z grows 2 units every second frame from {h}: {[s / 4096 for s in steps]}")
	heights = [word(k, 0x80) / 4096 for k in range(h, h + 16)]
	claim(heights == [v for v in HOP for _ in (0, 1)] + [0] * 4, f"the hop's heights: {heights}")
	seat = next((k for k in range(h, len(recs)) if word(k, 0x10) == seated), None)
	claim(seat is not None and seat <= h + 18, f"the look becomes {seated} at frame {seat}")
	if seat is None or seat + 1 + SEEN > len(recs):
		return 1
	got = [word(k, 0x8C) / 4096 for k in range(seat + 1, seat + 1 + SEEN)]
	phase = next((p for p in range(48) if all(rise(p + i) == g for i, g in enumerate(got))), None)
	claim(phase is not None, f"the rise from {seat + 1}: {sorted(set(got))[0]} to {sorted(set(got))[-1]}, "
	      f"surfRise's from frame {phase}")
	return 0 if ok else 1


if __name__ == "__main__":
	sys.exit(main())
