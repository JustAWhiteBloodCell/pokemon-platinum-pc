#!/usr/bin/env python3
"""The options' sound row, STEREO or MONO, as the game applies it (docs/design/play-audio.md, Mono).

From grass-jit.dst: X, four Downs and A open the OPTIONS screen; then Down to the sound row, Right (MONO), Left
(STEREO), Right (MONO), B, and A at YES, 30 frames apart (200 before the A, for the question). An exec hook on the
routine that applies the setting (0x02004FB8, the explainer's reading) logs each call's r0, and after each key the
mode the routine keeps (the byte at 0x021BEB80) and the options word (0x0227E214) are read.

Claims: each change of the row calls the routine at once with the row's new value, and the kept mode follows it; the
word takes MONO (bits 4-5 = 1) only once YES is chosen. Prints the log and one line a claim; exits 1 if one fails.
Interpreter, about 20 s. usage: run.sh tools/harness/audio_mono.py ROM"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from nds import ROOT, Nds  # noqa: E402

STATE = ROOT / ".harness/states/grass-jit.dst"
APPLY = 0x02004FB8
KEPT = 0x021BEB80
OPTIONS = 0x0227E214
SOUND_BITS = 4
STEREO, MONO = 0, 1


def main() -> int:
	if len(sys.argv) != 2:
		print(__doc__)
		return 2
	nds = Nds(sys.argv[1], jit=False)
	nds.load(str(STATE))
	nds.run(2)
	calls = []
	nds.hook("exec", APPLY, lambda a, _: calls.append(nds.register("r0")))
	nds.press("x", frames=4, release=40)
	for _ in range(4):
		nds.press("down", frames=4, release=20)
	nds.press("a", frames=4, release=120)
	nds.press("down", frames=4, release=26)
	seen = []
	for key, wait in (("right", 26), ("left", 26), ("right", 26), ("b", 200), ("a", 60)):
		before = len(calls)
		nds.press(key, frames=4, release=wait)
		word = nds.u16(OPTIONS)
		seen.append((key, calls[before:], nds.u8(KEPT), word >> SOUND_BITS & 3))
	for key, made, kept, bits in seen:
		print(f"{key:5} calls {made} kept {kept} word's sound bits {bits}")
	claims = {
		"Right, Left and Right call the routine at once with MONO, STEREO and MONO, and the kept mode follows":
			[s[1] for s in seen[:3]] == [[MONO], [STEREO], [MONO]] and [s[2] for s in seen[:3]] == [MONO, STEREO, MONO],
		"the word keeps STEREO until YES, then holds MONO":
			[s[3] for s in seen[:4]] == [STEREO] * 4 and seen[4][3] == MONO and seen[4][2] == MONO,
	}
	failed = False
	for claim, ok in claims.items():
		print("ok  " if ok else "FAIL", claim)
		failed = failed or not ok
	return 1 if failed else 0


if __name__ == "__main__":
	sys.exit(main())
